#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QBuffer>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTimer>
using namespace aureon;
using namespace aureon::desktop;
using namespace ui_test;
namespace {
struct TestVault final : providers::Vault {
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override { return "test-key"; }
};
struct Provider {
    QSemaphore go;
    std::atomic_int sent = 0;
    std::atomic_bool correctDetails = false;
    providers::Reply handle(const providers::Packet& p, const media::Work& work) {
        if (p.method == "POST") {
            const auto text = QJsonDocument::fromJson(p.body).object()["prompt"].toString();
            if (text.contains("red feather") && text.contains("profile"))
                correctDetails = true;
            const auto number = ++sent;
            for (int n = 0; !go.tryAcquire(1, 20); ++n) {
                work.check();
                if (n > 1200)
                    return {500, {}, 0};
            }
            return {200, QByteArray("{\"request_id\":\"frame-") + QByteArray::number(number) + "\"}", 0};
        }
        if (p.url.host() == "v3.fal.media") {
            QImage image(200, 180, QImage::Format_RGB32);
            image.fill(QColor("#508476"));
            QBuffer out;
            check(out.open(QIODevice::WriteOnly) && image.save(&out, "PNG"), "Simulate a PNG reply");
            return {200, out.data(), 0};
        }
        if (p.url.path().endsWith("/status"))
            return {200, R"({"status":"COMPLETED"})", 0};
        return {200, R"({"images":[{"url":"https://v3.fal.media/frame.png"}]})", 0};
    }
};
void exercise(Studio& app, Screen screen, Provider& provider) {
    auto& film = *app.film();
    auto* w = screen.window;
    w->resize(1220, 794);
    waitFor([&] { return w->isExposed(); }, "App open");
    screen.click("newProject");
    screen.click("createProject");
    screen.click("skipSetup");
    check(film.budget() == 0., "No implicit purchasing power");
    check(screen.get("budgetQuarter")->property("text").toString().contains("0.25"),
          "Discover the paid starting limit");
    screen.click("budgetQuarter");
    check(film.budget() == .25 && !provider.sent, "Positive allowance stays separate from spending");
    screen.click("budgetFree");
    check(film.budget() == 0 && !provider.sent, "Free-only mode is explicit");
    check(!screen.find("planVideoModel"), "Story is about the story, not the model");
    screen.click("roomShots");
    screen.click("browse-planVideoModel");
    screen.capture("all-models");
    screen.get("modelSearch")->setProperty("text", "Veo");
    screen.capture("veo");
    check(screen.get("modelResults")->property("count").toInt() == 10,
          "Veo results include both fal and Runway");
    auto* vendor = screen.get("modelVendor");
    const auto providers = film.videoProviders();
    for (int index = 0; index < providers.size(); ++index)
        if (providers[index].toMap()["id"] == "runway")
            vendor->setProperty("currentIndex", index + 1);
    screen.click("connect-runway.veo");
    screen.get("accountSecret");
    screen.click("closeAccounts");
    film.saveConnection("fal", "Test", {}, "test-key");
    waitFor([&] { return !app.busy() && !film.accounts().isEmpty(); }, "Save fake connection");
    film.setOnline(true);
    screen.click("planVideoModel");
    // The list opens at the chosen model. Bring the earlier entries into view before clicking.
    QTest::keyClick(w, Qt::Key_Home);
    screen.capture("shots-elo");
    screen.click("elo-fal.kling-pro");
    check(film.defaults()["motion"] == "fal.kling-pro" && !provider.sent,
          "Selecting a scored entry in Shots changes only the preferred model");
    film.prefer("image", "fal.flux");
    screen.click("roomAssets");
    screen.click("newAsset");
    screen.get("assetName")->setProperty("text", "Robin");
    screen.get("assetNotes")->setProperty("text", "Three views of a bird in a straw hat.");
    screen.capture("free-only");
    check(!screen.find("createAsset") && !provider.sent, "Explain a zero limit before starting");
    screen.click("allowEstimate-image");
    check(film.budget() == .25 && !provider.sent, "Setting a cap never sends a request");
    screen.click("assetOnly");
    waitFor([&] { return !app.busy() && film.assets().size() == 1; }, "Asset for direction");
    screen.click("editFront");
    screen.get("viewDirection")->setProperty("text", "Blue eyes");
    screen.click("generateDirection");
    waitFor([&] { return provider.sent == 1 && !app.busy(); }, "Front is running");
    screen.click("editProfile");
    screen.get("viewDirection")->setProperty("text", "Add one red feather and face right.");
    screen.capture("edit-profile");
    screen.click("generateDirection");
    waitFor([&] { return provider.sent == 2 && !app.busy(); },
            "Profile submitted before front finished");
    screen.click("studyBack");
    waitFor([&] { return provider.sent == 3 && !app.busy(); }, "All three are running");
    screen.get("newAsset");
    screen.capture("parallel");
    check(!screen.find("studyBack") && screen.find("cancelBack") && provider.correctDetails,
          "An active angle has its own cancel action and received its own prompt");
    screen.click("roomStory");
    screen.get("storyText")->setProperty("text", "A robin clears the hedge. She lands on a fence.");
    screen.click("roomAssets");
    waitFor(
        [&] {
            return !app.busy() && film.script() == "A robin clears the hedge. She lands on a fence.";
        },
        "Autosave while generating");
    film.prefer("motion", "local.story");
    screen.click("roomShots");
    check(film.working() && !film.videoWorking() && !film.canPlanShots() && film.suggestion().empty() &&
              film.shots().empty() && !screen.find("planPassage"),
          "No automatic shot conversion or dialog during images");
    screen.click("planFromStory");
    screen.get("skipAssets");
    check(!screen.find("planPassage"), "Unselected references require an explicit skip");
    screen.click("closePassage");
    check(!film.canPlanShots() && film.suggestion().empty(), "Cancel preserves gate");
    provider.go.release(1);
    waitFor([&] { return film.canPlanShots() && film.imageJobs().size() == 2 && !app.busy(); },
            "A ready picture unlocks planning while other images continue");
    screen.click("planFromStory");
    screen.get("storySection")->setProperty("currentIndex", 1);
    screen.get("planScenes")->setProperty("text", "1");
    screen.get("planShots")->setProperty("text", "1");
    screen.get("planClipSeconds")->setProperty("text", "5");
    screen.click("planPassage");
    screen.get("acceptSuggestion");
    check(film.suggestion()["source"] == "A robin clears the hedge." && film.imageJobs().size() == 2,
          "The user can plan a section and review it during parallel image generation");
    screen.capture("planning-during-images");
    provider.go.release(2);
    waitFor([&] { return !app.busy() && !film.working(); }, "Set ready");
    check(screen.find("acceptSuggestion") && film.shots().empty() && w->property("room") == "Shots",
          "Finishing images cannot close the active review or switch rooms");
    screen.click("acceptSuggestion");
    waitFor([&] { return !app.busy() && film.shots().size() == 1; }, "Selected shot saved");
    check(film.script().contains("fence.") && film.jobs().size() == 3 && provider.sent == 3,
          "Shot planning left the complete story and previously queued images intact");
    screen.click("roomAssets");
    check(app.error().isEmpty() && film.assets()[0].toMap()["approved"] == 3,
          "Live controls to finished set");
    screen.click("editProfile");
    check(screen.get("viewDirection")->property("text").toString().contains("red feather"),
          "Profile instructions retained");
    screen.click("cancelDirection");
    w->resize(900, 610);
    screen.capture("finished");

    film.prefer("motion", "fal.ltx");
    screen.click("roomShots");
    screen.click("addShot");
    auto* seconds = screen.find("shotSeconds");
    check(seconds && seconds->property("text") == "6",
          "An untouched new shot starts with a valid duration for the selected model");
    screen.get("shotPrompt")->setProperty("text", "The robin lifts one wing.");
    screen.capture("compatible-seconds");
    screen.click("allowEstimate-motion");
    check(film.budget() == .38 && provider.sent == 3, "The limit covers 6 seconds and all prior images");
    seconds->forceActiveFocus();
    QMetaObject::invokeMethod(seconds, "selectAll");
    QTest::keyClick(w, Qt::Key_7);
    check(seconds->property("text") == "7" && !screen.find("createShotVideo"),
          "Keep an incompatible typed length visible until explicitly corrected");
    screen.click("useFittingLength");
    check(seconds->property("text") == "6" && screen.find("createShotVideo"),
          "One action picks the closest supported duration without spending");
    film.prefer("motion", "fal.animate");
    check(seconds->property("text") == "6", "Selecting a different model preserves a deliberate length");
    screen.get("shotPrompt")->setProperty("text", "@Robin.profile lifts one wing. Locked camera.");
    screen.click("previewNewPrompt");
    auto* text = screen.get("modelDirection");
    check(text->property("text") == "Robin lifts one wing. Locked camera." &&
              screen.get("directionInputs")->property("count") == 1,
          "Inspect the exact direction and ordered guide frames before spending");
    screen.capture("model-direction");
    screen.click("closeDirection");
    check(provider.sent == 3 && film.jobs().size() == 3 && film.shots().size() == 1,
          "Previewing a direction makes no order and saves no shot");
    screen.click("cancelShot");
    screen.capture("saved-shot-small");
    const auto edge = [&](const char* name, bool bottom) {
        const auto* item = screen.get(name);
        return item->mapToScene(QPointF(0, bottom ? item->height() : 0)).y();
    };
    const auto gap = edge("previewSavedPrompt", false) - edge("allowEstimate-motion", true);
    check(gap >= 0 && gap < 40, "A take over the limit says so right above its button, in the smallest window");
    screen.click("previewSavedPrompt");
    screen.get("modelDirection");
    screen.click("closeDirection");
    check(provider.sent == 3 && app.error().isEmpty(), "Saved shot preview stays local");
    film.setBudget(5);
    film.storeShot({}, "At dusk", "Robin stands by the hedge.", 5);
    waitFor([&] { return !app.busy() && film.shots().size() == 2; }, "Add text-only shot");
    screen.click("matchAssets");
    screen.get("approveModels");
    screen.capture("match-assets");
    screen.click("backToModels");
    check(provider.sent == 3 && film.shots().last().toMap()["refs"].toList().isEmpty(),
          "Reviewing image matches saves no revision and orders nothing");
    film.prefer("motion", "fal.muse2");
    const auto shot = film.shots().last().toMap()["id"].toString();
    w->resize(1280, 960);
    screen.capture("shared-button");
    screen.click("openShared");
    screen.get("sharedLook")->setProperty("text", "Soft amber light, fine film grain");
    screen.get("sharedNarrator")->setProperty("text", "A warm older woman, close and dry");
    screen.capture("shared-look-and-sound");
    screen.click("saveShared");
    waitFor([&] { return !app.busy() && film.sharedDirection()["look"] == "Soft amber light, fine film grain"; },
            "Save what every shot shares");
    screen.click("previewSavedPrompt");
    const auto told = screen.get("modelDirection")->property("text").toString();
    check(told.contains("Soft amber light, fine film grain") && told.contains("No music, no score.") &&
              told.contains("Robin — a bird in a straw hat.") && !told.contains("older woman") && provider.sent == 3,
          "The preview shows the shared look and sound, and a narrator only where someone narrates");
    screen.capture("shared-in-prompt");
    screen.click("closeDirection");
    provider.go.release(1);
    film.generateVideos("fal.muse2", shot, {}, false);
    waitFor([&] { return !app.busy() && !film.working() && provider.sent == 4; },
            "Pause after invalid provider result");
    screen.click("openBlockingJob");
    const auto receipt = film.jobs().first().toMap()["id"].toString();
    screen.get(("resume-" + receipt).toUtf8().constData());
    screen.capture("recover-video");
    check(provider.sent == 4, "Opening the failed job never resubmits it");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonConcurrency");
    return runTests([&] {
        QTemporaryDir dir;
        check(dir.isValid() && QDir().mkpath(app.arguments()[2]), "Scratch directory");
        Provider provider;
        auto runtime = std::make_shared<providers::Runtime>();
        runtime->vault = std::make_shared<TestVault>();
        runtime->wire = [&](const providers::Packet& packet, const media::Work& work) {
            return provider.handle(packet, work);
        };
        Studio studio({app.arguments()[1], dir.filePath("projects"), dir.filePath("cache"),
                       dir.filePath("prefs.ini"), runtime});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Window opened");
        exercise(studio, {window, app.arguments()[2]}, provider);
    });
}

#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <QUuid>
using namespace ui_test;
using namespace aureon;
using namespace aureon::desktop;
namespace {
struct Local final : providers::Vault {
    QByteArray value;
    void save(const QString&, const QByteArray& token) override { value = token; }
    void remove(const QString&) override { value.clear(); }
    QByteArray read(const QString&) override { return value; }
};

void drive(Studio& studio, Screen screen, const QString& sample) {
    auto* w = screen.window;
    w->resize(1280, 720);
    waitFor([&] { return w->isExposed(); }, "Show");
    screen.get("homeConnections");
    screen.capture("projects-with-setup");
    screen.click("homeConnections");
    screen.get("service-runway");
    screen.click("closeAccounts");
    check(studio.film()->setupNeeded(),
          "Closing the setup hub from home does not silence the first project");
    screen.click("newProject");
    screen.click("createProject");
    waitFor([&] { return studio.editing() && !studio.busy(); }, "Project");
    auto& film = *studio.film();
    screen.capture("connections");
    for (auto service : {"fal", "runway", "replicate", "grok", "luma", "wavespeed", "higgs"})
        screen.get(("service-" + QString(service)).toLatin1().constData());
    check(screen.get("service-fal")->width() > 250 && screen.get("service-runway")->width() > 250,
          "Both columns have room for service names");
    screen.click("service-runway");
    screen.capture("connect-runway");
    screen.get("accountSecret")->setProperty("text", "discard-on-change");
    screen.click("allServices");
    screen.click("service-fal");
    check(screen.get("accountSecret")->property("text").toString().isEmpty(),
          "No credential crosses services");
    screen.click("allServices");
    screen.click("skipSetup");
    check(!film.setupNeeded() && !film.online() && film.budget() == 0,
          "Skip without enabling online activity");
    film.storeShot({}, "Light", "Sunlight over a valley.", 5);
    waitFor([&] { return film.shots().size() == 1 && !studio.busy(); }, "Shot");
    screen.click("roomShots");
    screen.click("connectionsButton");
    screen.click("service-fal");
    screen.click("enableOnline");
    check(film.online(), "Explicit online switch");
    screen.get("accountLabel")->setProperty("text", "Home");
    screen.get("accountSecret")->setProperty("text", QUuid::createUuid().toString(QUuid::Id128));
    screen.click("saveAccount");
    waitFor([&] { return !studio.busy() && film.accounts().size() == 1; }, "Account saved");
    screen.capture("saved-key");
    screen.click("testKey-Home");
    waitFor([&] { return !studio.busy(); }, "Account check completed");
    check(studio.error().isEmpty(), studio.error().toStdString());
    screen.click("nextSetup");
    screen.capture("writing-services");
    screen.click("plan-chatgpt");
    screen.capture("chatgpt-setup");
    screen.click("linkPlan");
    waitFor([&] { return !studio.busy() && film.defaults()["writer"] == "chatgpt"; },
            "ChatGPT through isolated SDK");
    screen.capture("linked-chatgpt");
    screen.click("nextSetup");
    screen.capture("defaults");
    check(!screen.get("selectedElo-default-motion")->property("text").toString().isEmpty(),
          "Default video picker displays Elo or Unrated badge");
    screen.click("default-motion");
    check(screen.get("elo-fal.muse2")->property("text").toString().contains("1260"),
          "Model list exposes the video benchmark");
    screen.capture("video-elo");
    QTest::keyClick(w, Qt::Key_Escape);
    QTest::qWait(60);
    screen.get("projectLimit")->setProperty("text", "5");
    screen.click("applyLimit");
    check(film.budget() == 5, "Cap");
    screen.click("finishSetup");
    const auto shot = film.shots().first().toMap()["id"].toString();
    auto models = screen.get("videoModel");
    check(models->property("count").toInt() >= 5 && models->property("currentValue") == "fal.muse2",
          "Start on the highest-rated model when the first account is linked");
    screen.click("roomStory");
    check(screen.get("writer")->property("currentValue") == "chatgpt", "Linked writer default");
    screen.get("storyText")->setProperty("text", "Evening snow.");
    screen.click("roomShots");
    screen.click("planFromStory");
    screen.click("planPassage");
    screen.capture("writing-review");
    screen.click("cancelWriting");
    waitFor([&] { return !studio.busy() && film.script() == "Evening snow."; },
            "Cancel preserves normal story autosave");
    screen.click("planFromStory");
    screen.click("planPassage");
    check(film.suggestion().isEmpty() && !film.writingReview().isEmpty(), "No silent plan calls");
    screen.click("sendWriting");
    screen.get("acceptSuggestion");
    screen.capture("draft-ready");
    screen.click("acceptSuggestion");
    waitFor([&] { return !studio.busy() && film.shots().size() == 4; }, "Accept proposed shots");
    models = screen.get("videoModel");
    check(models->property("currentValue") == "fal.muse2" && film.jobs().empty(),
          "Writer to preferred video model, no charge");
    film.prefer("motion", "fal.ltx");
    waitFor([&] { return models->property("currentValue") == "fal.ltx"; }, "Select discrete durations");
    check(screen.get("selectedElo-videoModel")->property("text").toString() == "Elo 827",
          "Closed video picker displays Elo badge without clipping");
    check(!screen.find("generateMissingVideos") &&
              screen.get("missingVideoIssue")->property("text").toString().contains("Light"),
          "Invalid batch identifies the incompatible shot before it can be submitted");
    film.prefer("motion", "fal.kling");
    screen.get("generateMissingVideos");
    screen.click("addShot");
    screen.get("shotPrompt")->setProperty("text", "Evening snow.");
    screen.click("polishVideo");
    screen.click("sendWriting");
    screen.get("acceptSuggestion");
    screen.capture("polish-video");
    screen.click("acceptSuggestion");
    check(screen.get("shotPrompt")->property("text") == "Snow falls at dusk." &&
              film.shots().size() == 4 && film.jobs().isEmpty(),
          "Review the polished shot before saving");
    screen.click("cancelShot");
    film.planMotion(shot, "fal.kling", "", 3, false);
    screen.capture("approval");
    check(!screen.find("approveRequest"), "Charge action starts disabled");
    screen.click("reviewConsent");
    check(film.review()["price"] == "$0.42" && screen.get("approveRequest")->isEnabled(),
          "Quote and review");
    screen.click("cancelRequest");
    check(film.review().empty() && film.jobs().empty(), "No job on cancel");
    w->resize(900, 610);
    const auto settle = [&] {
        waitFor([&] { return !studio.busy(); }, "Save creative change");
        check(studio.error().isEmpty(), studio.error().toStdString());
    };
    film.addAsset("Prop", "Sun", "Evening snow.");
    settle();
    const auto ref = film.assets().first().toMap()["id"].toString();
    film.importView(ref, "Main",
                    QUrl::fromLocalFile(QFileInfo(sample).absolutePath() + "/Rain/Wide.jpg"));
    settle();
    film.approveView(film.views(ref).first().toMap()["id"].toString());
    settle();
    film.storeShot(shot, "Light", "Watch the @Sun rise over a field.", 5);
    settle();
    film.setBudget(0);
    film.planMotion(shot, "fal.animate", "", 3, true);
    screen.capture("small-cost-limit");
    check(film.review()["price"] == "$0.63" && film.review()["unitCost"] == "$0.126" &&
              film.review()["references"].toList().size() == 1 &&
              !film.review()["issue"].toString().isEmpty(),
          "Audio-inclusive rate, total estimate and one named upload");
    check(!screen.get("reviewConsent")->property("checked").toBool(),
          "Every review starts without consent");
    check(screen.get("estimateTotal")->property("text").toString().contains("$0.63"),
          "Total price is visible");
    screen.click("reviewConsent");
    check(!screen.find("approveRequest"), "Consent alone cannot override the project budget");
    screen.click("reviewLimits");
    check(film.review().isEmpty() && screen.get("projectLimit")->property("text") == "0",
          "Jump directly to budget from a blocked review without reusing consent");
    screen.click("finishSetup");
    screen.click("roomAssets");
    check(screen.get("imageModel")->property("currentValue") == "chatgpt.image",
          "ChatGPT image tool chosen");
    screen.click("browse-imageModel");
    screen.get("modelSearch")->setProperty("text", "Nano Banana 2");
    screen.click("sortElo");
    check(screen.point("choose-fal.nano21").y() < screen.point("choose-fal.nano2").y(),
          "Higher Elo first when comparing images");
    screen.capture("image-elo");
    screen.click("falCatalog");
    waitFor([&] { return !studio.busy(); }, "First fal page");
    screen.get("modelSearch")->setProperty("text", "");
    screen.get("choose-fal.nano2");
    screen.click("moreFalModels");
    waitFor([&] { return !studio.busy(); }, "Second fal page");
    check(screen.get("modelResults")->property("count").toInt() == 2 && !screen.find("moreFalModels"),
          "Live results deduplicate pages and stop at the last cursor");
    check(screen.get("score-bytedance/seedream/v5.5/text-to-image")->property("text") == "Elo 1135" &&
              screen.find("configure-bytedance/seedream/v5.5/text-to-image"),
          "New live models offer configuration");
    screen.capture("fal-catalog");
    screen.click("configure-bytedance/seedream/v5.5/text-to-image");
    screen.get("useFalModel");
    screen.capture("fal-setup");
    screen.click("useFalModel");
    check(film.defaults()["image"].toString().endsWith("seedream/v5.5/text-to-image"),
          "Configure a live image model and select it for the project");
    screen.click("browse-imageModel");
    screen.get("modelSearch")->setProperty("text", "Nano Banana 2");
    screen.click("choose-fal.nano2");
    check(film.defaults()["image"] == "fal.nano2", "Select a supported fal image from the live catalog");
    film.prefer("image", "chatgpt.image");
    screen.click("editAsset");
    screen.click("polishImage");
    screen.click("sendWriting");
    screen.get("acceptSuggestion");
    screen.capture("polish-image");
    screen.click("acceptSuggestion");
    check(screen.get("assetNotes")->property("text") == "Snow falls at dusk." &&
              film.assets().first().toMap()["notes"] == "Evening snow.",
          "Image prompt remains a draft");
    screen.click("cancelAsset");
    check(screen.get("viewCost")->property("text").toString().contains("Plan usage"),
          "Plan usage is disclosed beside the generation action");
    screen.click("studyMain");
    screen.capture("small-plan-image");
    check(film.review().isEmpty(), "No redundant request confirmation");
    waitFor(
        [&] {
            return !studio.busy() && !film.working() &&
                   film.views(ref).first().toMap()["number"].toInt() == 2;
        },
        "ChatGPT image returned to the selected view");
    check(film.views(ref).first().toMap()["approved"].toBool(), "Requested image is ready to use");
    screen.capture("small-plan-result");
    film.prefer("image", "web.chatgpt");
    screen.click("studyMain");
    screen.capture("small-image-handoff");
    check(screen.get("imagePrompt")->property("text").toString().contains("Evening snow."),
          "Manual model selection offers a prepared prompt for the selected view");
    screen.click("cancelHandoff");
    screen.click("roomShots");
    screen.click("connectionsButton");
    screen.capture("small-setup");
    screen.click("service-higgs");
    screen.capture("small-broker");
    screen.get("brokerHost")->setProperty("text", "https://broker.example.org");
    screen.get("accountSecret")->setProperty("text", QString(36, 'S'));
    check(!screen.find("saveAccount"), "Scoped broker connection requires acknowledgement");
    screen.click("trustBroker");
    check(screen.point("saveAccount").y() < screen.point("nextSetup").y() - 62,
          "Broker save button reachable without scrolling at 900x610");
    screen.click("step1");
    screen.click("plan-gemini");
    screen.click("useBrowser");
    screen.capture("small-gemini");
    screen.click("step2");
    screen.capture("small-defaults");
    screen.click("finishSetup");
    check(film.defaults()["writer"] == "web.gemini", "Manual writing preference is separate");
    screen.click("roomShots");
    screen.click("planFromStory");
    screen.click("planPassage");
    screen.capture("gemini-review");
    screen.get("pastedReply")
        ->setProperty(
            "text",
            R"({"shots":[{"title":"Cloud","action":"Drift","seconds":4},{"title":"Peak","action":"Pan","seconds":5},{"title":"Sun","action":"Tilt","seconds":3}]})");
    screen.click("sendWriting");
    screen.get("acceptSuggestion");
    check(film.shots().size() == 4, "Pasting a reply still requires explicit approval");
    film.discardSuggestion();
    screen.click("roomShots");
    models = screen.get("videoModel");
    film.setOnline(false);
    const auto offline = film.choices("motion");
    check(!film.online() && models->property("count").toInt() == 2 && offline.size() == 2 &&
              models->property("currentValue") == "local.story" &&
              offline[0].toMap()["id"] == "local.story" && offline[1].toMap()["id"] == "local.canvas" &&
              !offline[0].toMap()["online"].toBool() && !offline[1].toMap()["online"].toBool(),
          "Offline keeps both local motion options and removes every remote action");
    screen.click("connectionsButton");
    screen.click("service-fal");
    screen.click("removeKey-Home");
    screen.click("confirmRemove");
    waitFor([&] { return !studio.busy() && film.accounts().isEmpty(); }, "Remove key");
    screen.click("step1");
    screen.click("plan-chatgpt");
    screen.click("disconnectPlan");
    screen.click("confirmUnlink");
    check(!film.subscriptions().first().toMap()["connected"].toBool(), "Unlink a subscription offline");
    screen.click("closeAccounts");
    screen.click("projectsButton");
    waitFor([&] { return !studio.editing() && !studio.busy(); }, "Return home");
    screen.click("newProject");
    screen.click("createProject");
    waitFor([&] { return studio.editing() && !studio.busy(); }, "Another project");
    check(!screen.find("skipSetup") && film.budget() == 0,
          "A deliberate skip is remembered and new project budgets remain zero");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("ConnectionTests");
    return runTests([&] {
        QTemporaryDir t;
        auto args = app.arguments();
        check(t.isValid() && QDir().mkpath(args.at(2)), "Test directory");
        auto runtime = std::make_shared<providers::Runtime>();
        runtime->vault = std::make_shared<Local>();
        runtime->clients = {t.filePath("signins"), args.at(3), args.at(3), {}};
        QDir().mkpath(t.filePath("signins/chatgpt"));
        QFile mode(t.filePath("signins/chatgpt/mode"));
        check(mode.open(QIODevice::WriteOnly) && mode.write("project") == 7,
              "Set up a fake subscription");
        mode.close();
        std::atomic_int calls = 0;
        runtime->wire = [&](const auto& packet, const auto&) {
            ++calls;
            if (packet.url.path() == "/v1/models") {
                check(packet.method == "GET" && packet.url.host() == "api.fal.ai" &&
                          packet.authorization.isEmpty() && packet.body.isEmpty() &&
                          (packet.url.query().contains("category=text-to-image") ||
                           packet.url.query().contains("expand=")),
                      "Public model lookup only");
                if (packet.url.query().contains("expand="))
                    return providers::Reply{
                        200,
                        R"({"models":[{"endpoint_id":"bytedance/seedream/v5.5/text-to-image","openapi":{"paths":{"/model":{"post":{"requestBody":{"content":{"application/json":{"schema":{"properties":{"prompt":{"type":"string"}},"required":["prompt"]}}}}}}}}}]})"};
                if (!packet.url.query().contains("cursor="))
                    return providers::Reply{
                        200,
                        R"({"models":[{"endpoint_id":"fal-ai/nano-banana-2","metadata":{"display_name":"Nano Banana 2","category":"text-to-image","status":"active"}}],"has_more":true,"next_cursor":"Mg"})"};
                check(packet.url.query().contains("cursor=Mg"), "Follow provider cursor");
                return providers::Reply{
                    200,
                    R"({"models":[{"endpoint_id":"fal-ai/nano-banana-2","metadata":{"display_name":"Duplicate","category":"text-to-image","status":"active"}},{"endpoint_id":"bytedance/seedream/v5.5/text-to-image","metadata":{"display_name":"Seedream 5.5","category":"text-to-image","status":"active"}}],"has_more":false})"};
            }
            check(packet.method == "GET" && packet.url.host() == "api.fal.ai" && packet.body.isEmpty(),
                  "Only a key check may leave setup");
            return providers::Reply{200, R"({"prices":[{"unit_price":0.084}]})"};
        };
        Studio studio(
            {args[1], t.path() + "/Movies", t.path() + "/cache", t.path() + "/local.ini", runtime});
        QQmlApplicationEngine engine;
        auto* w = openWindow(engine, studio);
        check(w, "Editor");
        drive(studio, {w, args.at(2)}, args[1]);
        check(calls == 4, "Only key check, requested catalog pages and model schema ran");
    });
}

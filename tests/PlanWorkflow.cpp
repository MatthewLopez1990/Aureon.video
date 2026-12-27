#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/GraphicDesk.hpp"
#include "apps/desktop/Studio.hpp"
#include <QGuiApplication>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
void wait(Studio& app) {
    check(QTest::qWaitFor([&] { return !app.busy() && !app.film()->working(); }, 12000),
          "Plan operation settles");
    check(app.error().isEmpty(), app.error().toStdString());
}
bool hasChoice(const QVariantList& list, const QString& id) {
    return std::ranges::any_of(list, [&](const QVariant& v) { return v.toMap()["id"] == id; });
}
struct Memory final : Vault {
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override { return "test-key"; }
};
void exercise(const QString& sample, const QString& client) {
    QTemporaryDir tmp;
    auto runtime = std::make_shared<Runtime>();
    runtime->clients = {tmp.filePath("signins"), client, client, {}};
    runtime->vault = std::make_shared<Memory>();
    std::atomic_int calls = 0;
    runtime->wire = [&](const Packet& p, const media::Work&) {
        ++calls;
        check(p.url == QUrl("https://api.replicate.com/v1/account") && p.method == "GET" &&
                  p.authorization == "Bearer test-key" && p.body.isEmpty(),
              "Only the requested connection test");
        return Reply{200, R"({"username":"test"})"};
    };
    Paths paths{sample, tmp.filePath("Movies"), tmp.filePath("cache"), tmp.filePath("preferences.ini"),
                runtime};
    const auto home = tmp.filePath("signins/chatgpt");
    QDir().mkpath(home);
    QFile mode(home + "/mode");
    check(mode.open(QIODevice::WriteOnly) && mode.write("project") == 7, "Fixture");
    mode.close();
    QUrl project;
    {
        Studio app(paths);
        auto& film = *app.film();
        check(!film.online() && film.setupNeeded() && film.videoProviders().size() == 7,
              "Optional first-run setup");
        app.createProject("Mountain", app.home());
        wait(app);
        project = app.folder();
        film.connectPlan("chatgpt");
        check(!app.error().isEmpty() && !app.busy(), "Offline blocks sign-in");
        app.clearError();
        film.saveConnection("replicate", "Studio", "", "test-key");
        wait(app);
        check(!film.online() && calls == 0 && film.budget() == 0,
              "Saving a key neither connects nor changes limits");
        film.setOnline(true);
        film.checkConnection("replicate", "Studio");
        wait(app);
        check(calls == 1 && film.defaults()["motion"] == "replicate.seedance",
              "Use a saved video service");
        film.connectPlan("chatgpt");
        wait(app);
        check(!film.setupNeeded() && hasChoice(film.choices("image"), "chatgpt.image") &&
                  film.defaults()["writer"] == "chatgpt" && film.defaults()["image"] == "chatgpt.image",
              "Pick connected writing and images");
        const QString text = "Evening snow.";
        film.prefer("motion", "replicate.seedance-start");
        film.assist("shots", text, "chatgpt", "");
        check(app.error().contains("Assets") && film.writingReview().isEmpty(),
              "Do not send a story for shots before images or explicit skip");
        app.clearError();
        film.prefer("motion", "replicate.seedance");
        check(film.canPlanShots() && film.assets().isEmpty(),
              "A pure text model can plan without assets");
        film.assist("shots", text, "chatgpt", "");
        check(!app.busy() && film.writingReview()["material"] == text &&
                  !QFileInfo::exists(home + "/turn"),
              "No writing request until consent");
        film.setOnline(false);
        film.approveWriting();
        check(film.writingReview().isEmpty() && !QFileInfo::exists(home + "/turn"),
              "Offline invalidates pending review");
        film.setOnline(true);
        film.assist("shots", text, "chatgpt", "");
        film.approveWriting();
        wait(app);
        check(film.suggestion()["shots"].toList().size() == 3 && film.shots().isEmpty(),
              "Preview an SDK draft");
        film.acceptSuggestion("");
        wait(app);
        check(film.shots().size() == 3 && film.jobs().isEmpty(),
              "Accepting a plan never purchases media");
        const auto shot = film.shots().first().toMap()["id"].toString();
        film.planMotion(shot, film.defaults()["motion"].toString(), "", 1, false);
        check(film.review()["prompt"] == "Snow above the pines" && film.review()["price"] == "$0.18" &&
                  film.review()["issue"].toString().contains("limit"),
              "Suggested shot goes to review with the video API cap");
        film.discardReview();
        film.assist("assets", text, "chatgpt", "");
        film.approveWriting();
        wait(app);
        film.acceptSuggestion("");
        wait(app);
        const auto asset = film.assets().first().toMap()["id"].toString();
        film.planImage(asset, "Main", "chatgpt.image");
        check(film.review()["subscription"].toBool() && film.review()["remote"].toBool() &&
                  film.review()["prompt"].toString().contains("Evening snow on the branches") &&
                  calls == 1,
              "Suggested reference uses the image tool, never an API key");
        film.approveReview();
        wait(app);
        check(!film.views(asset).first().toMap()["approved"].toBool() &&
                  film.views(asset).first().toMap()["number"].toInt() == 1 &&
                  film.jobs().first().toMap()["status"] == "Ready" &&
                  film.spending()["reserved"] == "$0.00" && !app.occupied(),
              "Image awaits approval, no API spend or automatic cut");
        film.connectPlan("claude");
        wait(app);
        film.assist("scene", text, "claude", "");
        film.approveWriting();
        wait(app);
        check(film.suggestion()["text"] == "Snow falls at dusk.", "Claude SDK result goes to review");
        film.discardSuggestion();
        film.setHandoff("gemini", true);
        film.assist("scene", text, "web.gemini", "");
        check(film.writingReview()["prompt"].toString().contains(text) && !app.busy(),
              "Manual Gemini handoff");
        film.approveWriting("The snow drifts across the screen.");
        wait(app);
        check(film.suggestion()["text"] == "The snow drifts across the screen.",
              "Review pasted writing");
        film.discardSuggestion();
        const auto original = film.script();
        QSignalSpy polished(&film, &Film::promptAccepted);
        film.assist("videoPrompt", "A close view", "web.gemini", "");
        film.approveWriting("A slow dolly toward the frosted window.");
        wait(app);
        film.acceptSuggestion("A slow dolly toward the frosted window.");
        check(polished.size() == 1 && polished.first().first() == "videoPrompt" &&
                  film.script() == original && film.jobs().size() == 1 && film.shots().size() == 3,
              "Improving one prompt only returns text to the open form");
        film.approveView(film.views(asset).first().toMap()["id"].toString());
        wait(app);
        film.assist("videoPrompt", "Pan to @Pine.Main", "web.gemini", "");
        film.approveWriting("Pan across the trees.");
        wait(app);
        film.acceptSuggestion("Pan across the trees.");
        check(!app.error().isEmpty() && polished.size() == 1 && !film.suggestion().isEmpty(),
              "Writer cannot silently drop an approved image");
        app.clearError();
        film.acceptSuggestion("Pan slowly to @Pine.Main");
        check(polished.size() == 2, "Accept a corrected prompt with references intact");
        film.setTargetSeconds(30);
        film.assist("shots", original, "web.gemini", "");
        check(film.writingReview()["instruction"].toString().contains("6") &&
                  film.writingReview()["instruction"].toString().contains("30"),
              "Give the writer the actual duration and number of shots");
        QJsonArray planned;
        for (int i = 0; i < 6; ++i)
            planned.append(QJsonObject{
                {"title", "Wind"}, {"action", "Tree " + QString::number(i)}, {"seconds", 5}});
        film.approveWriting(QString::fromUtf8(QJsonDocument(QJsonObject{{"shots", planned}}).toJson()));
        wait(app);
        check(film.suggestion()["shots"].toList().size() == 6 &&
                  film.suggestion()["shots"].toList().last().toMap()["action"] == "Tree 5",
              "Each returned shot is retained and timed once");
        film.setBudget(.4);
        check(film.suggestion()["seconds"] == 30 && film.suggestion()["shots"].toList().size() == 6,
              "Changing the allowance preserves every planned shot instead of truncating the board");
        film.setDraftShotSeconds(0, 7);
        check(film.suggestion()["shots"].toList().first().toMap()["seconds"] == 7 &&
                  film.suggestion()["durationMismatch"].toBool() &&
                  !film.suggestion()["issue"].toString().isEmpty(),
              "Custom per-shot duration flags model mismatch without overwriting the shot");
        film.fitDraftLengths();
        check(film.suggestion()["shots"].toList().first().toMap()["seconds"] == 5 &&
                  !film.suggestion()["durationMismatch"].toBool(),
              "Fit lengths snaps mismatched draft durations only when requested");
        film.prefer("motion", "local.story");
        check(film.suggestion()["seconds"] == 30 && film.suggestion()["shots"].toList().size() == 6 &&
                  film.suggestion()["shots"].toList().last().toMap()["action"].toString().startsWith(
                      "Tree 5"),
              "Changing the model preserves all six planned shots without another writer call");
        film.discardSuggestion();
        film.planShots(original, "web.gemini", "", 2, 4, 6);
        const auto planInstr = film.writingReview()["instruction"].toString();
        check(planInstr.contains("4") && planInstr.contains("2 scenes") &&
                  planInstr.contains("6 seconds") && planInstr.contains("Pine") &&
                  film.writingReview()["material"] == original,
              "Custom scene/shot/length planning passes asset context without mutating material");
        film.discardWriting();
        film.prefer("motion", "replicate.seedance");
        film.planShots(original, "web.gemini", "", 1, 3, 0);
        const auto varying = film.writingReview()["instruction"].toString();
        check(varying.contains("5, 10") && varying.contains("16:9"),
              "Writer sees discrete supported lengths and film framing");
        film.discardWriting();
        film.prefer("motion", "replicate.seedance");
        film.setBudget(0);
        film.setHandoff("gemini", false);
        film.prefer("writer", "chatgpt");
        film.prefer("image", "web.chatgpt");
        film.connectPlan("claude");
        wait(app);
        check(film.defaults()["writer"] == "chatgpt",
              "Checking another sign-in preserves the preferred writer");
        film.connectPlan("chatgpt");
        wait(app);
        check(film.defaults()["image"] == "web.chatgpt",
              "Checking a linked plan preserves the preferred image model");
        film.finishSetup();
        app.closeProject();
        wait(app);
    }
    {
        runtime->gate->store(false);
        Studio app(paths);
        auto& film = *app.film();
        check(film.online() && !film.setupNeeded() && film.defaults()["writer"] == "chatgpt" &&
                  film.defaults()["motion"] == "replicate.seedance" && calls == 1,
              "Restore explicit preferences without requests");
        app.openProject(project);
        wait(app);
        check(film.jobs().size() == 1 && film.historyIssue().isEmpty(),
              "Subscription image history reopens");
        film.createReference("Character", "Skier", "Evening snow. Front, side, back.", "chatgpt.image");
        wait(app);
        check(film.jobs().size() == 4 && film.assets().last().toMap()["approved"] == 3 &&
                  !app.occupied() && calls == 1 && film.budget() == 0,
              "One isolated SDK batch returns three usable angles with zero API spend");
        const auto skier = film.assets().last().toMap()["id"].toString();
        const auto id = film.views(skier).first().toMap()["id"].toString();
        auto onDisk = Project::open(project.toLocalFile());
        auto tasks = Jobs::open(*onDisk);
        check(tasks.entries[1].request.references.isEmpty() &&
                  tasks.entries[2].request.references.size() == 1 &&
                  tasks.entries[2].request.references.first().version == id &&
                  tasks.entries[3].request.references == tasks.entries[2].request.references,
              "Later angles are linked to the exact front created in this set");
        onDisk.reset();
        const auto asset = film.assets().first().toMap()["id"].toString();
        app.closeProject();
        wait(app);
        app.trySample();
        wait(app);
        app.splitAt(96);
        wait(app);
        auto main = app.sequenceId();
        film.setOnline(false);
        film.quickEdit("Evening snow", true, {});
        check(!app.error().isEmpty() && !app.busy() && app.sequenceId() == main, "Offline guard");
        app.clearError();
        film.setOnline(true);
        film.quickEdit("Evening snow invalid", true, {});
        check(QTest::qWaitFor([&] { return !app.busy(); }, 12000) && !app.error().isEmpty() &&
                  app.sequenceList().size() == 1 && app.duration() == 240,
              "Invalid AI range creates no cut");
        app.clearError();
        QSignalSpy notices(&app, &Studio::notice);
        film.quickEdit("Evening snow director bad review", true, {}, "story", 3, true);
        wait(app);
        check(app.duration() == 72 && app.sequenceId() != main && !notices.isEmpty() &&
                  notices.last().first().toString().contains("first pass"),
              "An invalid second pass preserves a safe first cut and tells the editor");
        app.switchCut(main);
        wait(app);
        QFile::remove(home + "/reviewed");
        film.quickEdit("Evening snow director", true, {}, "story", 3, true);
        wait(app);
        check(app.duration() == 72 && app.first() >= 108 && app.clipCount() == 2 &&
                  app.graphics()->items().size() == 1 && QFileInfo::exists(home + "/reviewed"),
              "Director mode sends a second pass over selects, trims and obeys the runtime");
        app.switchCut(main);
        wait(app);
        film.quickEdit("Evening snow", true, {});
        wait(app);
        check(app.sequenceId() != main && app.clipCount() == 2 && app.first() == 106 &&
                  app.duration() == 100 && app.graphics()->items().size() == 1 &&
                  app.graphics()->items().first().toMap()["name"] == "Snow" &&
                  app.selectedPart()["gain"] == .75,
              "Astra reorders and cuts visible footage with graphics and levels");
        app.setLevels(3, 4, 5, 6, .5);
        wait(app);
        check(app.selectedPart()["gain"] == .5 && app.selectedPart()["pictureOut"] == 4 &&
                  app.selectedPart()["fadeIn"] == 5 && app.graphics()->items().size() == 1,
              "Manual edit after AI");
        const auto editFolder = app.folder();
        auto edited = app.sequenceId();
        const auto logo = tmp.filePath("brand.png");
        QImage mark(64, 32, QImage::Format_ARGB32);
        mark.fill(Qt::cyan);
        check(mark.save(logo), "Local logo");
        app.graphics()->addPicture(QUrl::fromLocalFile(logo));
        wait(app);
        const auto graphics = app.graphics()->items();
        check(QFile::remove(logo), "Remove original logo");
        app.closeProject();
        wait(app);
        app.openProject(editFolder);
        wait(app);
        check(app.sequenceId() == edited && app.graphics()->items() == graphics && graphics.size() == 2 &&
                  app.selectedPart()["gain"] == .5,
              "Reopen independent graphics and mix");
        app.switchCut(main);
        wait(app);
        check(app.duration() == 240, "Original retained");

        // Astra Sweetener on existing cut.
        QFile::remove(home + "/sweetened");
        film.quickEdit("Evening snow", true, {}, "sweetener");
        wait(app);
        const auto pickClip = [&](int frame) {
            app.selectClip(app.visibleParts(frame, frame + 1).first().toMap()["id"].toString());
            wait(app);
        };
        check(app.sequenceId() != main && app.clipCount() == 2 && app.graphics()->items().size() == 2 &&
                  QFileInfo::exists(home + "/sweetened"),
              "Astra Sweetener creates a sweetened cut with timed layers");
        pickClip(0);
        const auto names = [&] {
            QStringList list;
            for (const auto& item : app.graphics()->items())
                list << item.toMap()["name"].toString();
            return list.join(", ");
        };
        check(names().contains("Evening Snow") && names().contains("Chapter One") &&
                  !app.selectedPart()["keys"].toList().isEmpty(),
              "Astra Sweetener places animated graphics on their track and moves the camera");
        pickClip(app.duration() - 2);
        check(app.selectedPart()["dissolve"].toInt() > 0 &&
                  app.selectedPart()["audioCrossfade"].toInt() > 0,
              "Astra Sweetener adds A/V crossfade across seam");

        // Offline Sweetener on existing cut.
        app.switchCut(main);
        wait(app);
        film.quickEdit("", false, {}, "sweetener");
        wait(app);
        check(app.sequenceId() != main && app.clipCount() == 2 && app.limiting(),
              "Offline Sweetener enables limiter and preserves clips");
        pickClip(app.duration() - 2);
        check(app.selectedPart()["audioCrossfade"].toInt() > 0,
              "Offline Sweetener adds audio crossfade");

        // 3-pass Director's cut + Sweetener.
        app.switchCut(main);
        wait(app);
        QFile::remove(home + "/reviewed");
        QFile::remove(home + "/sweetened");
        film.quickEdit("Evening snow director", true, {}, "story", 3, true, true);
        wait(app);
        check(app.sequenceId() != main && app.clipCount() == 2 && app.graphics()->items().size() == 3 &&
                  QFileInfo::exists(home + "/reviewed") && QFileInfo::exists(home + "/sweetened"),
              "3-pass Director's cut + Sweetener runs selection, review, and sweetener passes");
        pickClip(0);
        check(names().contains("Evening Snow"),
              "3-pass cut carries Sweetener graphics");
        pickClip(app.duration() - 2);
        check(app.selectedPart()["dissolve"].toInt() > 0 &&
                  app.selectedPart()["audioCrossfade"].toInt() > 0,
              "3-pass cut carries Sweetener A/V crossfade");

        app.switchCut(main);
        wait(app);
        check(app.duration() == 240 && app.graphics()->items().isEmpty(), "Original cut remains untouched");
        app.closeProject();
        wait(app);
        app.openProject(project);
        wait(app);
        film.planImage(asset, "Main", "chatgpt.image");
        film.disconnectPlan("chatgpt");
        wait(app);
        check(film.review().isEmpty() && !hasChoice(film.choices("image"), "chatgpt.image") &&
                  film.defaults()["writer"] != "chatgpt" && film.defaults()["image"] != "chatgpt.image",
              "Disconnect clears reviews and defaults");
        film.removeConnection("replicate", "Studio");
        wait(app);
        check(!hasChoice(film.choices("motion"), "replicate.seedance") && calls == 1,
              "No background video API calls");
        film.setOnline(false);
        film.assist("scene", "Evening snow", "claude", "");
        check(!app.error().isEmpty() && film.writingReview().isEmpty(), "Offline blocks SDK writing");
    }
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1), app.arguments().at(2)); });
}

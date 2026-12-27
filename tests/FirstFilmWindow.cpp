#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void firstFilm(Studio& app, Screen ui, bool apple) {
    auto* window = ui.window;
    window->resize(1440, 900);
    waitFor([&] { return window->isExposed(); }, "Expose workspace");
    auto& film = *app.film();
    auto settle = [&] {
        check(QTest::qWaitFor([&] { return !app.busy() && !film.working(); }, 120000), "Task finished");
        check(app.error().isEmpty(), app.error().toStdString());
        QTest::qWait(160);
    };
    ui.capture("home");
    ui.click("newProject");
    ui.click("createProject");
    ui.click("skipSetup");
    settle();
    check(window->property("room") == "Story", "Start with an idea goes directly to Story");
    auto text = ui.get("storyText");
    check(text->setProperty("text", "A fox steps onto fresh snow. A pine branch scatters flakes over "
                                    "its nose. It disappears into the trees."),
          "Enter a story");
    ui.capture("story");
    check(!ui.find("suggestShots"), "Story has no shot creation buttons");
    ui.click("roomShots");
    ui.click("planFromStory");
    ui.get("passageWriter")->setProperty("currentIndex", apple ? 1 : 0);
    check(!ui.find("planPassage") && ui.find("skipAssets"), "Select references or skip explicitly");
    ui.capture("passage");
    ui.click("skipAssets");
    settle();
    ui.capture("suggestions");
    check(film.shots().size() == 0 && !film.suggestion().isEmpty(),
          "Existing script and shot board intact");
    ui.click("acceptSuggestion");
    settle();
    check(film.shots().size() == 3 && !app.occupied(), "Review before assembly");
    ui.click("assemble");
    if (!apple) {
        check(film.assembly().value("winter").toBool() &&
                  ui.get("illustratedSample")->property("checked").toBool(),
              "A matching sample illustration is an explicit choice");
    }
    ui.capture("plan");
    ui.click("approveAssembly");
    settle();
    check(app.clipCount() == 3 && app.sequenceList().size() == 2 && app.ready(), "First editable film");
    const int full = app.duration();
    ui.capture("draft");
    ui.click("editAssistant");
    ui.click("shortenChoice");
    ui.capture("proposal");
    ui.click("applyChange");
    settle();
    check(app.duration() < full, "Reviewed trim applied");
    ui.click("undoButton");
    settle();
    check(app.duration() == full, "Undo restores cut");
    ui.click("roomSound");
    app.player()->seek(12);
    ui.click("cueStart");
    app.player()->seek(73);
    ui.click("cueEnd");
    ui.capture("sound");
    ui.click("createCue");
    ui.click("approveRequest");
    settle();
    check(film.takes().first().toMap()["sound"].toBool(), "New sound in review");
    ui.click("keepCue");
    settle();
    ui.click("insertCue");
    settle();
    check(app.clipCount() == 4 && app.hasAudio(), "Separate sound cue");
    const auto sound = app.selectedPart();
    check(sound["audioLane"].toInt() == 0 && sound["soundAt"].toInt() == 12 &&
              sound["soundEnd"].toInt() - sound["soundFirst"].toInt() == 61,
          "Place the exact marked range on the first available track");
    check(app.tracks().last().toMap()["contents"].toString().contains("Wind"),
          "Mixer labels identify the cue");
    ui.click("roomSound");
    auto* slider = ui.get("trackVolume0");
    auto oldRevision = app.revision();
    slider->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Left);
    QTest::qWait(380);
    settle();
    check(app.revision() == oldRevision + 1 && app.tracks().last().toMap()["gain"].toDouble() < 1,
          "Keyboard volume change is saved as a single edit");
    ui.click("roomEdit");
    ui.click("selectFirstClip");
    ui.click("panelsButton");
    ui.click("colorChoice");
    ui.capture("color");
    auto before = app.revision();
    ui.click("applyWarm");
    settle();
    check(app.revision() == before + 1 && app.selectedPart()["warmth"].toDouble() > 0, "Color applied");
    ui.click("motionTab");
    ui.click("setMotionKey");
    settle();
    check(app.selectedPart()["keys"].toList().size() == 1, "Keyframe saved");
    ui.capture("motion");
    ui.click("exportButton");
    ui.click("shareOption");
    ui.click("startExport");
    settle();
    waitFor([&] { return !app.exporting(); }, "Export", making);
    check(app.error().isEmpty() && !app.lastExport().isEmpty(), "Final first film exported");
    ui.click("doneExport");
    window->resize(940, 640);
    ui.click("roomStory");
    ui.capture("story-small");
    ui.click("roomSound");
    ui.capture("sound-small");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("FirstFilm");
    return runTests([&] {
        QTemporaryDir temp;
        auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Scratch");
        Studio editor(
            {args[1], temp.path() + "/Movies", temp.path() + "/cache", temp.path() + "/cfg.ini"});
        QQmlApplicationEngine engine;
        auto* w = openWindow(engine, editor);
        check(w, "Load window");
        firstFilm(editor, {w, args.at(2)}, args.contains("--apple"));
    });
}

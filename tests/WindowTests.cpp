#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon::desktop;
namespace {
using ui_test::Screen;
using ui_test::waitFor;
void exercise(Studio& studio, Screen ui) {
    auto* window = ui.window;
    window->resize(1440, 900);
    waitFor([&] { return window->isExposed(); }, "Window is exposed");
    const bool keyboard = QGuiApplication::platformName() == "offscreen";
    if (keyboard)
        window->requestActivate();
    check(ui.get("betaLabel")->property("text") == "beta" && window->title() == "Aureon.video beta",
          "The opening screen and window say this is a beta");
    const auto* about = window->findChild<QObject*>("aboutDialog");
    check(about && about->property("title") == "Aureon.video beta", "About says this is a beta");
    ui.capture("projects");
    ui.click("trySample");
    waitFor([&] { return studio.ready() && studio.player()->presented() == 0; },
            "Sample loads first frame");
    ui.capture("edit");
    ui.click("playButton");
    waitFor([&] { return studio.player()->position() >= 6; }, "Play advances the timeline");
    if (keyboard) {
        check(window->isActive(), "Keyboard test requires an active window");
        QTest::keyClick(window, Qt::Key_Space);
    } else
        ui.click("playButton");
    QTest::qWait(80);
    check(!studio.player()->playing() && studio.player()->position() < 220, "Pause should be immediate");
    const int at = studio.player()->position();
    if (keyboard)
        QTest::keyClick(window, Qt::Key_Right);
    else
        ui.click("nextFrame");
    waitFor([&] { return studio.player()->presented() == at + 1; }, "Step a frame");
    auto* clip = ui.get("videoClip");
    const auto right = ui.point("trimEnd");
    const int dx = qRound(clip->width() / 5.);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, right);
    for (int i = 1; i <= 10; ++i)
        QTest::mouseMove(window, right - QPoint(dx * i / 10, 0), 12);
    check(studio.revision() == 1, "No intermediate trim commits");
    ui.capture("drag");
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, right - QPoint(dx, 0));
    waitFor([&] { return studio.duration() == 192 && studio.revision() == 2; },
            "Drag shortens to 192 in one revision");
    ui.capture("trimmed");
    ui.click("undoButton");
    waitFor([&] { return studio.duration() == 240; }, "Undo restores");
    ui.click("redoButton");
    waitFor([&] { return studio.duration() == 192; }, "Redo trims");
    ui.click("trimButton");
    ui.capture("duration");
    ui.click("cancelTrim");
    ui.click("saveButton");
    waitFor([&] { return !studio.busy(); }, "Save completes");
    check(QFileInfo::exists(studio.folder().toLocalFile() + "/project.backup.sqlite"),
          "Recovery copy present");
    ui.click("projectsButton");
    waitFor([&] { return !studio.editing(); }, "Home");
    ui.capture("recent");
    ui.click("recent0");
    waitFor(
        [&] { return studio.ready() && studio.duration() == 192 && studio.player()->presented() == 0; },
        "Reopen");
    window->resize(1280, 720);
    ui.capture("compact");
    ui.click("exportButton");
    ui.click("movOption");
    ui.capture("export");
    check(ui.find("shareOption"), "MP4 sharing option in export review");
    window->resize(900, 610);
    ui.click("startExport");
    auto* cancel = ui.get("exportButton");
    auto* helpButton = ui.get("helpButton");
    check(studio.exporting() && cancel->property("text").toString().startsWith("Cancel"),
          "A running export exposes its cancel and progress action");
    // The label grows as the export runs, and the bar follows on the next frame.
    waitFor(
        [&] {
            const auto cancelBox = cancel->mapRectToScene(cancel->boundingRect());
            return cancelBox.right() <= window->width() - 6 && cancelBox.width() >= cancel->implicitWidth() &&
                   helpButton->mapRectToScene(helpButton->boundingRect()).right() <= cancelBox.left();
        },
        "Progress label fits and stays reachable beside Help");
    ui.capture("compact-export-running");
    window->resize(1280, 720);
    waitFor([&] { return !studio.exporting() && !studio.busy(); }, "UI export completion");
    check(studio.error().isEmpty(), studio.error().toStdString());
    ui.capture("finished");
    ui.click("doneExport");
    const auto movie = studio.suggestedMovie().toLocalFile();
    check(QFileInfo::exists(movie), "Movie saved by the window");
#ifdef __APPLE__
    check(QProcess::execute(QCoreApplication::applicationDirPath() + "/verify_movie",
                            {movie, "0", "192"}) == 0,
          "Independent decode of the movie from the UI");
#endif
    ui.click("exportButton");
    ui.click("shareOption");
    ui.capture("share");
    ui.click("startExport");
    waitFor([&] { return !studio.exporting(); }, "Shareable movie exported");
    check(studio.error().isEmpty(), studio.error().toStdString());
    const auto share = studio.movieFormat(studio.suggestedMovie(), "mp4");
    check(QFileInfo::exists(share.toLocalFile()) && studio.lastExport()["movie"].toUrl() == share,
          "MP4 output and receipt");
#ifdef __APPLE__
    check(QProcess::execute(QCoreApplication::applicationDirPath() + "/verify_movie",
                            {share.toLocalFile(), "0", "192"}) == 0,
          "Independent decode of MP4 exported from the UI");
#endif
    ui.click("doneExport");
    studio.resumeGuide();
    if (keyboard) {
        QTest::keyClick(window, Qt::Key_T);
        ui.get("trimSeconds");
        QTest::keyClick(window, Qt::Key_6);
        QTest::keyClick(window, Qt::Key_Return);
        waitFor([&] { return studio.duration() == 144; }, "Keyboard duration in seconds");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        waitFor([&] { return studio.duration() == 192; }, "Keyboard undo");
    }
    window->resize(940, 640);
    ui.capture("small");
    check(ui.find("playButton") && ui.find("undoButton") && ui.find("fitButton") &&
              ui.find("exportButton"),
          "Compact essentials");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
void navigation(Studio& studio, Screen ui, const QString& fixture) {
    auto* window = ui.window;
    window->resize(1440, 900);
    ui.click("projectsButton");
    waitFor([&] { return !studio.editing(); }, "Projects reopens");
    ui.click("newProject");
    ui.capture("new");
    ui.click("createProject");
    ui.click("skipSetup");
    waitFor([&] { return studio.editing() && !studio.busy(); }, "Create a new project");
    check(window->property("room") == "Story", "Story comes before the edit bay");
    ui.click("skipToEdit");
    check(!studio.occupied() && studio.guideStep() == 0, "New guide at Add");
    ui.capture("empty");
    ui.click("guideSkip");
    check(!studio.guideVisible(), "Skip without changing project");
    ui.click("guideButton");
    check(studio.guideVisible() && studio.guideStep() == 0, "Resume");
    auto* picker = window->findChild<QObject*>("moviePicker");
    check(picker, "Guide targets a real file picker");
    // Isolate the file picker from the other bundled demo folders and their platform-specific sort.
    QTemporaryDir footage;
    const auto input = QUrl::fromLocalFile(footage.filePath(QFileInfo(fixture).fileName()));
    check(footage.isValid() && QFile::copy(fixture, input.toLocalFile()), "Stage a user clip");
    const auto folder = QUrl::fromLocalFile(footage.path());
    check(picker->setProperty("currentFolder", folder), "Start picker in test directory");
    ui.click("guideAction");
    waitFor([&] { return picker->property("visible").toBool(); }, "File picker visible");
    QTest::qWait(150);
    auto* delegate = ui.get("fileDialogDelegate0");
    const auto at = delegate->mapToScene(delegate->boundingRect().center()).toPoint();
    Screen{delegate->window(), ui.output}.capture("picker");
    QTest::mouseDClick(delegate->window(), Qt::LeftButton, Qt::NoModifier, at);
    waitFor([&] { return studio.importReady() || !studio.error().isEmpty(); }, "Source reviewed");
    check(studio.error().isEmpty(), studio.error().toStdString());
    check(studio.importName() == QFileInfo(input.toLocalFile()).fileName(), "Selected file");
    window->requestActivate();
    waitFor([&] { return window->isActive(); }, "Return focus from the Qt file picker");
    ui.capture("review");
    ui.click("confirmImport");
    waitFor([&] { return studio.ready() && !studio.busy(); }, "Add file from picker");
    check(!studio.isSample() && studio.guideStep() == 1, "File import is not the sample entry point");
    ui.click("guideAction");
    ui.get("trimSeconds");
    waitFor([&] { return ui.find("trimSeconds") && ui.find("trimSeconds")->hasActiveFocus(); },
            "Duration has keyboard focus");
    QTest::keyClick(window, Qt::Key_8);
    check(ui.get("trimSeconds")->property("text").toString() == "8", "Replace duration by typing");
    QTest::keyClick(window, Qt::Key_Return);
    waitFor([&] { return studio.duration() == 192 && studio.guideStep() == 2; },
            "Guide reaches export only on edit");
    ui.click("guideBack");
    check(studio.guideStep() == 1 && studio.duration() == 192, "Back doesn't undo");
    ui.click("guideAction");
    ui.click("guideAction");
    ui.click("cancelMovie");
    ui.click("panelsButton");
    ui.capture("panels");
    ui.click("inspectorChoice");
    ui.capture("inspector");
    check(ui.find("inspectorPanel") != nullptr, "Panels opens inspector");
    ui.click("helpButton");
    ui.click("replayChoice");
    check(studio.guideStep() == 0 && studio.duration() == 192, "Help replays without touching the cut");
    ui.click("guideAction");
    ui.click("guideAction");
    ui.click("videoLock");
    waitFor([&] { return studio.videoLocked(); }, "Lock video");
    check(!ui.find("trimButton"), "Lock disables trims");
    ui.click("videoLock");
    waitFor([&] { return !studio.videoLocked(); }, "Unlock video");
    QTest::keyClick(window, Qt::Key_F);
    check(window->property("focusedViewer").toBool(), "Viewer focus mode");
    QTest::keyClick(window, Qt::Key_Escape);
    check(!window->property("focusedViewer").toBool(), "Exit viewer focus mode");
    ui.click("panelsButton");
    ui.click("resetChoice");
    check(!ui.find("inspectorPanel"), "Reset panels");
    window->resize(940, 640);
    ui.click("binButton");
    waitFor([&] { return ui.find("projectBin") != nullptr; }, "Bin available on compact layout");
    ui.capture("drawer");
    QTest::keyClick(window, Qt::Key_Escape);
    check(studio.error().isEmpty(), studio.error().toStdString());
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("AureonWindowTests");
    return runTests([&] {
        const auto args = app.arguments();
        QTemporaryDir temp;
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test directories");
        QString home = temp.path() + "/Movies";
        if (args.size() == 4) {
            home = QFileInfo(args.at(3)).absoluteFilePath();
            check(app.platformName() != "offscreen" && QDir().mkdir(home),
                  "Use a new folder for the demonstration");
        }
        Studio studio({args.at(1), home, temp.path() + "/Cache", temp.path() + "/local.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load workspace");
        exercise(studio, {window, args.at(2)});
        if (app.platformName() == "offscreen")
            navigation(studio, {window, args.at(2)}, args.at(1));
    });
}

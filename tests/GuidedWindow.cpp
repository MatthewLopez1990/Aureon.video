#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void exercise(Studio& editor, Screen ui) {
    auto* window = ui.window;
    window->resize(1280, 720);
    waitFor([&] { return window->isExposed(); }, "Show project picker");
    QElapsedTimer timer;
    timer.start();
    ui.click("trySample");
    waitFor([&] { return editor.ready() && editor.guideStep() == 1; }, "Add sample");
    auto* action = ui.get("guideAction");
    check(action->property("text").toString().contains("8"),
          "Suggest a concrete trim for the teaching clip");
    auto* dialogs = window->property("dialogs").value<QObject*>();
    auto* tools = dialogs->property("workbench").value<QObject*>();
    for (int page : {0, 1, 2, 3, 4, 5}) {
        check(
            QMetaObject::invokeMethod(tools, "show", Q_ARG(QVariant, page), Q_ARG(QVariant, QString())),
            "Open editing tools");
        ui.get("closeTools");
        ui.capture("tool-" + QString::number(page));
        ui.click("closeTools");
    }
    check(QMetaObject::invokeMethod(tools, "show", Q_ARG(QVariant, 3), Q_ARG(QVariant, QString())),
          "Open generation range");
    ui.get("gapPrompt")->setProperty("text", "Close on a valley at sunrise.");
    ui.click("reviewGap");
    ui.get("approveRequest");
    check(editor.film()->review()["prompt"] == "Close on a valley at sunrise." &&
              editor.film()->review()["seconds"] == 3 && editor.film()->jobs().empty(),
          "Review the range without submitting it");
    ui.click("approveRequest");
    ui.get("compareA");
    ui.click("closeComparison");
    check(editor.clipCount() == 1 && editor.duration() == 240 && editor.film()->takes().size() == 1,
          "Reviewing a returned take leaves the accepted sequence alone");
    ui.capture("try");
    ui.click("guideAction");
    waitFor([&] { return editor.duration() == 192 && editor.guideStep() == 2; },
            "One-click guided trim");
    check(editor.revision() == 2 && editor.canUndo(), "Guide uses one ordinary edit command");
    ui.click("guideAction");
    check(ui.get("shareOption")->property("active").toBool(), "MP4 selected automatically");
    ui.click("startExport");
    check(QTest::qWaitFor([&] { return !editor.exporting() && !editor.lastExport().isEmpty(); }, 25000),
          "Guided export");
    qInfo() << "Automatic sample walkthrough to receipt, including one screenshot, ms"
            << timer.elapsed();
    auto movie = editor.lastExport()["movie"].toUrl().toLocalFile();
    check(QFileInfo(movie).isFile() && movie.endsWith(".mp4") && !editor.guideVisible(),
          "Guided output available");
    ui.get("showExport");
    ui.get("playExport");
    ui.capture("saved");
    ui.click("publishYouTube");
    check(ui.get("youtubeVisibility")->property("currentIndex").toInt() == 0 &&
              !ui.find("youtubeUpload"),
          "YouTube defaults to private and requires sign-in");
    ui.capture("youtube");
    ui.click("sheetClose");
    ui.click("undoButton");
    waitFor([&] { return editor.duration() == 240; }, "User can return to first cut");
    ui.click("redoButton");
    waitFor([&] { return editor.duration() == 192; }, "Redo sample edit");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("GuidedFilmCheck");
    return runTests([&] {
        QTemporaryDir temp;
        check(temp.isValid() && QDir().mkpath(app.arguments().at(2)), "Prepare session");
        Studio studio({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("cache"),
                       temp.filePath("state.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Show home");
        exercise(studio, {window, app.arguments().at(2)});
    });
}

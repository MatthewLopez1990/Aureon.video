#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void checkCache(Studio& editor, Screen ui) {
    waitFor([&] { return ui.window->isExposed(); }, "Show editor");
    ui.click("trySample");
    waitFor([&] { return editor.ready() && editor.player()->presented() == 0; },
            "Ready with live previews");
    auto proxy = editor.preview()->pictures;
    auto project = editor.folder();
    check(ui.point("exportButton").x() < ui.window->width(),
          "Export is reachable in the compact toolbar");
    ui.click("helpButton");
    ui.click("storageItem");
    waitFor([&] { return !editor.busy() && editor.cacheBytes() > 0; }, "Inspect preview storage");
    check(editor.cacheLimit() == 4, "Default budget");
    auto* limit = ui.get("cacheLimit");
    limit->setProperty("currentIndex", 0);
    ui.click("saveCacheLimit");
    waitFor([&] { return !editor.busy() && editor.cacheLimit() == 1; }, "Change cache allowance");
    ui.click("clearUnused");
    waitFor([&] { return !editor.busy(); }, "Clean idle previews");
    check(QFileInfo::exists(proxy) && editor.ready(), "Never remove the active preview");
    ui.click("closeStorage");
    ui.click("projectsButton");
    waitFor([&] { return !editor.editing(); }, "Return to Projects");
    editor.clearUnused();
    waitFor([&] { return !editor.busy(); }, "Free inactive previews");
    check(!QFileInfo::exists(proxy) && editor.cacheBytes() == 0, "Release space when project is closed");
    editor.openProject(project);
    waitFor([&] { return editor.ready() && !editor.busy(); }, "Rebuild from the untouched original");
    check(QFileInfo::exists(proxy) && editor.duration() == 240 && !editor.canRedo(),
          "Cache is regenerable");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonStorageCheck");
    return runTests([&] {
        QTemporaryDir temp;
        Paths paths{app.arguments().at(1), temp.filePath("Movies"), temp.filePath("Previews"),
                    temp.filePath("Studio.ini")};
        {
            Studio editor(paths);
            QQmlApplicationEngine engine;
            auto* window = openWindow(engine, editor);
            check(window, "Load window");
            checkCache(editor, {window, {}});
        }
        Studio next(paths);
        check(next.cacheLimit() == 1, "Per-device budget persists");
    });
}

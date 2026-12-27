#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include "apps/desktop/ui/DisplayLayout.hpp"
#include <QJsonArray>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <qpa/qplatformnativeinterface.h>
using namespace ui_test;
using namespace aureon::desktop;
class QOffscreenPlatformNativeInterface;
namespace {
// Use the Qt offscreen test plugin's configuration hook. This never changes a physical display.
void displays(int width = 0, int height = 0, int dpi = 96) {
    auto* native = QGuiApplication::platformNativeInterface();
    using Configure = void (*)(const QJsonObject&, QOffscreenPlatformNativeInterface*);
    auto set = reinterpret_cast<Configure>(native->nativeResourceForIntegration("setConfiguration"));
    check(set, "Qt offscreen configuration hook");
    QJsonArray list{QJsonObject{{"name", "Edit desk"}, {"width", 1700}, {"height", 1050}}};
    if (width)
        list.append(QJsonObject{{"name", "Reference screen"},
                                {"x", 1700},
                                {"y", -50},
                                {"width", width},
                                {"height", height},
                                {"logicalDpi", dpi},
                                {"logicalBaseDpi", 96}});
    set(QJsonObject{{"screens", list}}, reinterpret_cast<QOffscreenPlatformNativeInterface*>(native));
    QCoreApplication::processEvents();
    check(QGuiApplication::screens().size() == (width ? 2 : 1), "Virtual monitor count");
}
void work(Studio& editor, Screen ui, const QString& temp) {
    auto* w = ui.window;
    waitFor([&] { return w->isExposed(); }, "Main exposed");
    w->requestActivate();
    auto* layout = w->findChild<DisplayLayout*>("displays");
    check(layout, "Layout owner");
    QSignalSpy lost(layout, &DisplayLayout::displayLost);
    ui.click("trySample");
    waitFor([&] { return editor.ready() && editor.player()->presented() == 0; }, "Open clip");
    editor.splitAt(96);
    waitFor([&] { return !editor.busy() && editor.clipCount() == 2; }, "Split clip");
    auto id = editor.selectedId();
    auto revision = editor.revision();
    auto* master = editor.player();
    // A second screen is added while the project is open. Only an explicit move can detach.
    displays(1280, 800);
    check(ui.get("videoFrame")->window() == w && ui.get("lanes")->window() == w,
          "Stays docked on connect");
    ui.click("detachViewer");
    auto* viewer = ui.get("videoFrame")->window();
    check(viewer != w && viewer->screen() != w->screen(), "Viewer on display two");
    auto saved = layout->capture(viewer);
    check(layout->matches(saved), "Saved placement matches the second monitor");
    displays(866, 650, 120);
    waitFor([&] { return viewer->screen()->availableGeometry().contains(viewer->geometry()); },
            "Panel stays reachable at smaller scale");
    master->seek(12);
    master->toggle();
    waitFor([&] { return master->position() >= 17; }, "Playback on separate screen");
    displays();
    waitFor([&] { return ui.get("videoFrame")->window() == w && !viewer->isVisible(); },
            "Reattach when viewer screen is removed");
    check(master->playing() && !layout->matches(saved) && lost.count() == 1,
          "Clock continues and missing display is invalidated");
    master->pause();
    displays(1440, 900);
    ui.click("detachTimeline");
    auto* timeline = ui.get("lanes")->window();
    check(timeline != w && timeline->screen() != w->screen(), "Timeline on display two");
    QSignalSpy done(&editor, &Studio::exportReady);
    editor.exportMovie(QUrl::fromLocalFile(temp + "/screen.mov"));
    check(editor.exporting(), "Render started");
    master->toggle();
    waitFor([&] { return master->playing() && master->position() >= 22; },
            "Shared transport active during export");
    displays();
    waitFor([&] { return ui.get("lanes")->window() == w && !timeline->isVisible(); },
            "Reattach timeline during render");
    check(master->playing() && master == editor.player() && editor.selectedId() == id &&
              revision == editor.revision() && lost.count() == 2,
          "One continuing transport, selection and revision");
    master->pause();
    check(QTest::qWaitFor([&] { return !editor.exporting(); }, 30000), "Export completed after unplug");
    check(editor.error().isEmpty() && done.count() == 1 && done.at(0).at(2).toInt() == 240,
          "Recovered export from all originals");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (QGuiApplication::platformName() != "offscreen")
        return 77;
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonDisplayCheck");
    return runTests([&] {
        QTemporaryDir temp;
        check(temp.isValid(), "Test folder");
        displays();
        Studio studio({app.arguments().at(1), temp.filePath("movies"), temp.filePath("cache"),
                       temp.filePath("local.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load workspace");
        work(studio, {window, {}}, temp.path());
    });
}

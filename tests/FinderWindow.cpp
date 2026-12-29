#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace aureon::desktop;
using namespace ui_test;
namespace {
void shortcut(Screen ui, const QString& query, bool inspect = false) {
    auto* w = ui.window;
    w->requestActivate();
    waitFor([&] { return w->isActive(); }, "Primary window ready");
    QTest::keyClick(w, Qt::Key_K, Qt::ControlModifier);
    auto* box = ui.get("findTool");
    waitFor([&] { return box->hasActiveFocus(); }, "Search ready for typing");
    for (auto ch : query)
        QTest::keyClick(w, Qt::Key(ch.toUpper().unicode()));
    QTest::qWait(100);
    check(box->property("text").toString().toLower() == query, "Shortcuts cannot steal search text");
    if (inspect)
        ui.capture("finder");
    QTest::keyClick(w, Qt::Key_Return);
    QTest::qWait(120);
}
void exercise(Studio& app, Screen ui) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Show Projects");
    shortcut(ui, "appearance");
    ui.click("look-Tide");
    ui.click("cancelAppearance");
    check(!app.editing(), "Preview a workspace palette without opening a project");
    shortcut(ui, "sample");
    waitFor([&] { return app.ready(); }, "Find sample by keyboard");
    auto rev = app.revision();
    shortcut(ui, "volume", true);
    auto* mixer = w->findChild<QWindow*>("floating-mixer");
    waitFor([&] { return mixer && mixer->isVisible(); }, "Find sound controls using everyday words");
    shortcut(ui, "one screen");
    waitFor([&] { return !mixer->isVisible(); }, "Return to a single screen");
    auto openTool = [&](const QString& query, const char* control) {
        shortcut(ui, query);
        check(ui.find(control), "Find a timeline tool without changing the cut");
        QTest::keyClick(w, Qt::Key_Escape);
        QTest::qWait(100);
    };
    openTool("astra", "localCut");
    openTool("compose", "makeScore");
    openTool("contrast settings", "applyAppearance");
    openTool("fade", "applyLevels");
    shortcut(ui, "logo");
    check(ui.get("addPicture"), "Find where a logo is added");
    ui.click("roomEdit");
    shortcut(ui, "brightness");
    waitFor([&] { return ui.find("inspectorPanel") && w->property("inspectorPage") == "Color"; },
            "Reveal color controls");
    shortcut(ui, "side by side");
    auto* lanes = ui.get("lanes");
    auto* surface = ui.get("videoFrame");
    const auto onRight = [&] {
        return lanes->mapToScene({0, 0}).x() > surface->mapToScene({0, 0}).x() + surface->width();
    };
    waitFor(onRight, "Place the timeline beside the viewer");
    ui.capture("beside");
    shortcut(ui, "save layout");
    shortcut(ui, "creator");
    waitFor([&] { return !onRight(); }, "Switch to creator");
    shortcut(ui, "guided");
    waitFor(onRight, "Switching back restores unsaved panel positions");
    shortcut(ui, "reset layout");
    waitFor([&] { return !onRight() && !ui.find("inspectorPanel"); }, "Reset the current preset");
    shortcut(ui, "my layout");
    waitFor(onRight, "Saved layout remains available");
    shortcut(ui, "reset layout");
    w->resize(900, 610);
    ui.capture("compact");
    ui.click("panelsButton");
    ui.click("findPanel");
    waitFor([&] { return ui.find("findTool"); }, "Panels links to searchable tools");
    ui.capture("finder-small");
    QTest::keyClick(w, Qt::Key_Escape);
    check(app.revision() == rev && app.duration() == 240, "Tool discovery never edits the cut");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("ToolSearch");
    return runTests([&] {
        QTemporaryDir temp;
        check(temp.isValid() && QDir().mkpath(app.arguments().at(2)), "Test folder");
        Studio editor({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("cache"),
                       temp.filePath("prefs.ini")});
        QQmlApplicationEngine engine;
        auto* w = openWindow(engine, editor);
        check(w, "Launch finder workspace");
        exercise(editor, {w, app.arguments().at(2)});
    });
}

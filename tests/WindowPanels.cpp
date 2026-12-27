#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
QString detachName(QString id) {
    id[0] = id.at(0).toUpper();
    return "detach" + id;
}
QQuickItem* get(Screen ui, const QString& name) {
    return ui.get(name.toUtf8().constData());
}
void click(Screen ui, const QString& name) {
    ui.click(name.toUtf8().constData());
}
void menu(Screen ui, const QString& id, bool shown) {
    ui.click("panelsButton");
    auto* row = get(ui, id + "Choice");
    check(row->property("checkable").toBool() && row->property("checked").toBool() == shown,
          "Window state agrees for " + id.toStdString());
    click(ui, id + "Choice");
}
void roundTrip(Screen ui, const QString& id) {
    const auto button = detachName(id);
    auto* detach = get(ui, button);
    check(detach->property("text") == "Detach" && detach->window() == ui.window,
          "Attached action for " + id.toStdString());
    auto* area = get(ui, "surface-" + id);
    const auto topRight = area->mapToScene(QPointF(area->width(), 0));
    const auto edge = detach->mapToScene(QPointF(detach->width(), 0));
    check(qAbs(topRight.x() - edge.x()) <= 40 && qAbs(topRight.y() - edge.y()) < 46,
          "Detach at top right of " + id.toStdString());
    click(ui, button);
    waitFor([&] { return area->window() != ui.window && area->window() && area->window()->isVisible(); },
            "Live panel moves to its own window");
    auto* dock = get(ui, "dock-" + id);
    auto* separate = dock->window();
    waitFor([&] { return separate && separate->isExposed(); }, "Separate panel displayed");
    Screen{separate, ui.output}.capture("detached-" + id);
    check(separate == area->window() && dock->property("text") == "Reattach" &&
              dock->mapToScene(QPointF(dock->width(), 0)).x() > separate->width() - 50,
          "Floating action at top right of " + id.toStdString());

    click(ui, "dock-" + id);
    waitFor([&] { return area->window() == ui.window && area->isVisible() && !separate->isVisible(); },
            "Reattach restores the same content");
    check(get(ui, button)->property("text") == "Detach", "Restored action");
}
void exercise(Studio& editor, Screen ui) {
    auto* w = ui.window;
    w->resize(1540, 950);
    waitFor([&] { return w->isExposed(); }, "Workspace");
    ui.click("trySample");
    waitFor([&] { return editor.ready() && !editor.busy(); }, "Load clip");
    check(ui.get("panelsButton")->property("text") == "Window", "Window menu is labeled");
    ui.capture("edit");
    const auto initial = editor.revision();
    ui.click("panelsButton");
    ui.capture("window");
    ui.click("colorChoice");
    ui.get("applyWarm");
    ui.capture("grade");
    ui.click("advancedColor");
    auto* shadows = ui.get("color-shadows");
    shadows->forceActiveFocus(Qt::TabFocusReason);
    check(shadows->hasActiveFocus() && !w->property("playKeys").toBool(),
          "Slider focus owns the arrow keys");
    QTest::keyClick(w, Qt::Key_Right);
    check(editor.player()->position() == 0, "Grading does not move the playhead");
    waitFor([&] { return !editor.busy() && editor.selectedPart()["shadows"].toDouble() > 0; },
            "Grade changes the selected clip");
    ui.capture("advanced");
    check(editor.revision() == initial + 1, "One adjustment, one edit");
    roundTrip(ui, "color");
    check(get(ui, "color-shadows") == shadows, "Color settings and expanded controls survive a move");
    ui.click("resetGrade");
    waitFor([&] { return !editor.busy() && editor.selectedPart()["shadows"].toDouble() == 0; },
            "Reset grade");
    editor.undo();
    waitFor([&] { return !editor.busy() && editor.selectedPart()["shadows"].toDouble() > 0; },
            "Undo restores advanced color");
    const auto edited = editor.revision();
    ui.click("motionTab");
    auto* fade = ui.get("pictureFadeIn");
    fade->setProperty("value", 6);
    roundTrip(ui, "motion");
    check(fade->property("value").toInt() == 6, "Unapplied fade survives detachment");
    ui.click("clipTab");
    roundTrip(ui, "inspector");
    menu(ui, "scopes", false);
    ui.click("rgbScopes");
    ui.capture("scopes");
    auto* tint = ui.get("color-tint");
    check(tint->mapToScene({0, tint->height()}).y() <= ui.get("resetGrade")->mapToScene({0, 0}).y(),
          "All five advanced controls fit beside displayed scopes at desktop size");
    roundTrip(ui, "scopes");
    menu(ui, "scopes", true);
    roundTrip(ui, "bin");
    roundTrip(ui, "viewer");
    auto* lanes = ui.get("lanes");
    ui.click("zoomIn");
    const auto zoom = lanes->property("contentWidth").toDouble();
    roundTrip(ui, "timeline");
    check(ui.get("lanes") == lanes && qAbs(lanes->property("contentWidth").toDouble() - zoom) < 2,
          "Moving a timeline keeps its zoom");
    editor.guideBack();
    const auto step = editor.guideStep();
    roundTrip(ui, "guide");
    check(editor.guideStep() == step, "Reattach does not advance the walkthrough");
    editor.resumeGuide();
    ui.click("detachViewer");
    ui.click("detachTimeline");
    ui.click("detachColor");
    check(ui.get("videoFrame")->window() != ui.get("lanes")->window() &&
              ui.get("dock-color")->window() != w,
          "Multiple independent windows");
    ui.click("panelsButton");
    ui.click("bringAllBack");
    waitFor(
        [&] { return ui.find("detachColor") && ui.find("detachViewer") && ui.find("detachTimeline"); },
        "Bring all back after several panels move");
    menu(ui, "timeline", true);
    check(!ui.find("lanes"), "Hide timeline");
    menu(ui, "timeline", false);
    check(ui.get("lanes") == lanes, "Show timeline");
    menu(ui, "viewer", true);
    check(!ui.find("videoFrame"), "Hide viewer");
    menu(ui, "viewer", false);
    ui.get("videoFrame");
    menu(ui, "mixer", false);
    check(w->property("room") == "Edit" && ui.get("surface-mixer")->window() == w &&
              ui.get("lanes")->window() == w && ui.get("videoFrame")->window() == w,
          "Window can show the mixer beside the viewer and timeline");
    ui.capture("edit-mixer");
    roundTrip(ui, "mixer");
    check(w->property("room") == "Edit", "Reattaching the mixer preserves Edit");
    menu(ui, "mixer", true);
    check(!ui.find("surface-mixer"), "Hide mixer in the edit room");
    ui.click("roomSound");
    for (auto id : {"mixer", "sound", "cues"})
        roundTrip(ui, id);
    ui.capture("sound");
    ui.click("roomAssets");
    menu(ui, "assets", true);
    check(!ui.find("surface-assets"), "Hide the current room's asset list");
    menu(ui, "views", true);
    ui.click("showRoomPanels");
    check(ui.find("surface-assets") && ui.find("surface-views"),
          "Recover after hiding every panel in a room");
    menu(ui, "assets", true);
    ui.click("open-assets");
    check(ui.find("surface-assets") && !ui.find("open-assets"), "A closed panel leaves a tab in every room");
    for (auto id : {"assets", "views"})
        roundTrip(ui, id);
    ui.capture("assets");
    ui.click("roomShots");
    check(ui.find("surface-direction") && ui.find("surface-takes"),
          "Panels closed in an older version, which had no tabs, come back after the update");
    ui.capture("shots");
    for (auto id : {"shots", "direction", "takes"})
        roundTrip(ui, id);
    check(editor.revision() == edited, "Window controls never edit the movie");
    ui.click("roomStory");
    ui.capture("story");
    auto* text = ui.get("storyText");
    text->setProperty("text", "Unfinished scene");
    roundTrip(ui, "script");
    check(ui.get("storyText") == text && text->property("text") == "Unfinished scene",
          "Script survives detachment");
    roundTrip(ui, "planner");
    ui.click("detachScript");
    ui.click("roomEdit");
    waitFor([&] { return !editor.busy() && w->property("room") == "Edit"; },
            "Switch rooms while keeping the floating script");
    ui.click("panelsButton");
    check(ui.get("scriptChoice")->property("checked").toBool(),
          "Window still shows a script detached in another room");
    QTest::keyClick(w, Qt::Key_Escape);
    auto* live = ui.get("storyText");
    check(live->window() != w, "Keep the script available beside Edit");
    live->setProperty("text", "Unfinished script in second window");
    ui.click("dock-script");
    waitFor([&] { return !editor.busy() && w->property("room") == "Story"; }, "Return to Story");
    check(ui.get("storyText") == live && live->property("text") == "Unfinished script in second window",
          "Changing rooms and reattaching never loses a pending edit");
    ui.click("roomEdit");
    QTest::qWait(120);
    waitFor([&] { return !editor.busy() && w->property("room") == "Edit"; }, "Save dirty story");
    w->resize(900, 610);
    ui.capture("compact");
    ui.click("colorButton");
    ui.get("applyWarm");
    QTest::qWait(300);
    ui.capture("compact-color");
    auto* frame = ui.get("videoFrame");
    auto* color = ui.get("surface-color");
    check(frame->mapToScene({frame->width(), 0}).x() <= color->mapToScene({0, 0}).x(),
          "Color controls leave the full preview visible on a small screen");
    for (auto name : {"panelsButton", "detachTimeline", "detachGuide"}) {
        const auto* tool = ui.get(name);
        check(tool->mapToScene({tool->width(), 0}).x() <= color->mapToScene({0, 0}).x() ||
                  tool->mapToScene({0, tool->height()}).y() <= color->mapToScene({0, 0}).y(),
              "Compact controls do not cover " + std::string(name));
    }
    roundTrip(ui, "color");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("WindowPanels");
    return runTests([&] {
        QTemporaryDir temp;
        auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio({args[1], temp.filePath("Movies"), temp.filePath("Cache"),
                       temp.filePath("preferences.ini")});
        {
            // What 0.24 saved after Shot details and Takes were closed.
            QSettings old(studio.layoutFile().toLocalFile(), QSettings::IniFormat);
            old.beginGroup("workspace");
            old.setValue("v2/hiddenPanels", QStringList{"direction", "takes"});
            old.setValue("v2/openedVersion", "0.24.0");
        }
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Launch panel tests");
        exercise(studio, {window, args[2]});
    });
}

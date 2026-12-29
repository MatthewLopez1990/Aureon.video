#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void checkDragTarget(Studio& studio, Screen ui) {
    const auto second = studio.selectedId();
    const auto revision = studio.revision();
    const auto start = ui.point("selectFirstClip");
    const auto end = start + QPoint(90, 0);
    QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(ui.window, end, 12);
    check(studio.selectedId() != second, "Drag started on the first clip");
    studio.selectClip(second);
    QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, end);
    waitFor([&] { return !studio.busy(); }, "Finish drag after selection changed");
    check(studio.revision() == revision && studio.selectedPart()["at"].toInt() == 96 &&
              studio.error().isEmpty(),
          "A drag cannot move a different clip");
}
void checkClipDialogs(Studio& studio, Screen ui) {
    const auto second = studio.selectedId();
    const auto revision = studio.revision();
    ui.click("panelsButton");
    ui.click("inspectorChoice");
    ui.click("detachTimeline");
    check(ui.get("lanes")->window() != ui.window, "Edit from a detached timeline");
    auto* detached = ui.get("lanes")->window();
    const auto usual = detached->size();
    for (int width : {700, 744, 784, 860, 960, 1000, 1130, 1172, 1332, 1553, 1632, 1932}) {
        detached->resize(width, usual.height());
        QTest::qWait(60);
        auto* dock = ui.get("dock-timeline");
        check(QRectF(QPointF(), detached->size()).contains(dock->mapRectToScene(dock->boundingRect())),
              "The entire Reattach control fits a timeline of width " + std::to_string(width));
    }
    detached->resize(usual);
    QTest::qWait(60);
    const auto inspectorPosition = [&] { return ui.get("inspectorPanel")->mapToScene(QPointF()); };
    const auto docked = inspectorPosition();
    auto changeSelection = [&](const char* action, const char* apply) {
        ui.click(action);
        auto* button = ui.get(apply);
        check(button->window() == ui.window && !button->property("hint").toString().isEmpty(),
              "Clip sheet opens on the main window with a hint");
        const auto normal = ui.window->size();
        ui.window->resize(ui.window->minimumSize());
        ui.capture(QString("compact-") + action);
        check(QRect(QPoint(), ui.window->size()).contains(ui.point(apply)),
              std::string("Compact window can reach ") + apply);
        ui.click("selectFirstClip");
        check(studio.selectedId() != second && !button->isVisible(),
              std::string("A changed selection dismisses ") + action);
        check(studio.revision() == revision && studio.first() == 0 && studio.end() == 96,
              "Selecting a different clip must not apply the previous clip's values");
        ui.window->resize(normal);
        studio.selectClip(second);
        // A native resize event can arrive after the requested window size has changed.
        waitFor([&] { return inspectorPosition() == docked; }, "Inspector settled after resizing");
    };
    changeSelection("levelsButton", "applyLevels");
    changeSelection("trimButton", "applyTrim");
    changeSelection("openSoundEdges", "applySoundRange");
    changeSelection("moveClip", "applyMove");
    ui.click("trimButton");
    auto* apply = ui.get("applyTrim");
    auto* timeline = ui.get("addMarker")->window();
    QTest::mouseClick(timeline, Qt::LeftButton, Qt::NoModifier, ui.point("addMarker"));
    check(!apply->isEnabled(), "Block Apply while another edit is committing");
    waitFor([&] { return !studio.busy() && studio.revision() != revision; }, "Edit in other window");
    check(studio.selectedId() == second && !apply->isVisible(),
          "A changed sequence invalidates the sheet even on the same clip");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.markers().isEmpty(); }, "Restore split cut");
    ui.click("moveClip");
    ui.get("moveDestination")->setProperty("text", "120");
    ui.click("applyMove");
    waitFor([&] { return !studio.busy() && studio.selectedPart()["at"].toInt() == 120; },
            "A fresh Move sheet edits the intended clip");
    check(studio.selectedId() == second && studio.selectedPart()["soundAt"].toInt() == 120,
          "Linked sound follows the moved clip");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.selectedPart()["at"].toInt() == 96; },
            "Undo restores the original clip position");
    ui.click("dock-timeline");
    ui.click("panelsButton");
    ui.click("inspectorChoice");
    studio.player()->seek(96);
}
void exercise(Studio& studio, Screen ui) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Native edit window");
    if (QGuiApplication::platformName() == "offscreen")
        w->requestActivate();
    ui.click("trySample");
    waitFor([&] { return studio.ready() && studio.player()->presented() == 0; }, "Ready");
    studio.player()->seek(96);
    waitFor([&] { return studio.player()->presented() == 96; }, "Frame under playhead");
    ui.capture("ready");
    ui.click("splitButton");
    check(studio.error().isEmpty(), studio.error().toStdString());
    waitFor([&] { return !studio.busy() && studio.clipCount() == 2; }, "Split into shots");
    check(studio.duration() == 240 && studio.selectedPart()["at"].toInt() == 96, "Select second shot");
    ui.capture("split");
    ui.click("levelsButton");
    ui.click("softEdges");
    ui.capture("levels");
    ui.click("applyLevels");
    waitFor([&] { return !studio.busy() && studio.selectedPart()["pictureIn"] == 12; }, "Picture fade");
    check(studio.selectedPart()["fadeOut"] == 12, "Linked audio fade");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.selectedPart()["pictureIn"] == 0; },
            "Undo both fades");
    const auto shot = studio.selectedId();
    ui.click("graphicsButton");
    ui.click("template-title");
    waitFor([&] { return !studio.busy() && studio.graphics()->items().size() == 1; }, "Title");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.graphics()->items().isEmpty(); }, "Undo title");
    ui.click("roomEdit");
    studio.selectClip(shot);
    ui.click("quickEditButton");
    ui.capture("quick-edit");
    ui.click("localCut");
    waitFor([&] { return !studio.busy() && studio.sequenceList().size() == 2 && studio.duration() < 240; }, "Local cut tightens footage");
    studio.switchCut(studio.sequenceList().first().toMap()["id"].toString());
    waitFor([&] { return !studio.busy() && studio.duration() == 240; }, "Original intact");
    studio.selectClip(studio.visibleParts(96, 240).first().toMap()["id"].toString());
    studio.player()->seek(96);
    checkDragTarget(studio, ui);
    checkClipDialogs(studio, ui);
    ui.click("openSoundEdges");
    ui.click("startEarly");
    ui.click("applySoundRange");
    waitFor([&] { return !studio.busy() && studio.selectedPart()["audioLane"].toInt() == 1; },
            "Independent edge chooses a free track");
    check(studio.selectedPart()["soundAt"].toInt() == 84 && studio.duration() == 240,
          "Half-second audio lead");
    ui.click("addMarker");
    waitFor([&] { return studio.markers().size() == 1; }, "Marker on playhead");
    ui.capture("j-cut");
    ui.click("detachViewer");
    auto* second = w->findChild<QQuickWindow*>("floating-viewer");
    waitFor([&] { return second && second->isVisible(); }, "Viewer in a second window");
    check(ui.get("videoFrame")->window() == second, "Viewer belongs to floating window");
    auto* original = studio.player();
    ui.click("playButton");
    waitFor([&] { return original->playing() && original->position() > 99; }, "One shared transport");
    second->close();
    waitFor([&] { return ui.get("videoFrame")->window() == w; }, "Close re-docks");
    check(original == studio.player() && original->playing(), "No duplicate or stopped transport");
    original->pause();
    ui.click("detachTimeline");
    auto* timeline = ui.get("lanes")->window();
    check(timeline != w, "Move timeline independently");
    ui.click("undoButton");
    waitFor([&] { return !studio.busy() && studio.markers().isEmpty(); }, "Shared undo");
    ui.click("dock-timeline");
    waitFor([&] { return ui.get("lanes")->window() == w; }, "Restore timeline");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("PrecisionWindow");
    return runTests([&] {
        QTemporaryDir t;
        const auto args = app.arguments();
        check(t.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio(
            {args.at(1), t.path() + "/Projects", t.path() + "/Cache", t.path() + "/preferences.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load editor");
        exercise(studio, {window, args.at(2)});
    });
}

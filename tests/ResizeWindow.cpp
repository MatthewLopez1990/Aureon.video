#include "FoxWindow.hpp"
#include <QJSValue>
#include <cmath>

using namespace fox_test;
namespace {
// Every room has dividers. Dragging one gives its panel more room, the size is remembered, and
// a double-click or Reset layout brings the usual size back.
void drag(Fox& fox, const char* name, int across, int down) {
    auto& ui = fox.ui;
    const auto from = ui.point(name);
    auto* window = ui.get(name)->window();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 4; ++i) {
        QTest::mouseMove(window, from + QPoint(across * i / 4, down * i / 4));
        QTest::qWait(15);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + QPoint(across, down));
    QTest::qWait(40);
}
double size(Fox& fox, const char* name) {
    return fox.ui.get(name)->property("size").toDouble();
}
void moves(Fox& fox, const char* name, int across, int down) {
    const auto before = size(fox, name);
    const auto place = fox.ui.point(name);
    drag(fox, name, across, down);
    const auto moved = fox.ui.point(name) - place;
    check(std::abs(size(fox, name) - before) > 20 && moved.x() * across >= 0 && moved.y() * down >= 0 &&
              moved.manhattanLength() > 20,
          std::string("Drag ") + name + ": " + std::to_string(before) + " to " +
              std::to_string(size(fox, name)) + ", moved " + std::to_string(moved.x()) + "," +
              std::to_string(moved.y()));
}
// Controls in a panel that scrolls up and down must end inside it. A row of chips may scroll sideways.
void findCut(QQuickItem* item, double edge, QStringList& cut) {
    if (!item->isVisible() || item->opacity() == 0)
        return;
    if (item->inherits("QQuickFlickable")) {
        const auto width = item->width();
        if (item->property("orientation").toInt() == Qt::Horizontal)
            return;
        edge = std::min(edge, item->mapToScene(QPointF(width, 0)).x());
    }
    if (item->inherits("QQuickControl") && item->width() > 0) {
        const auto right = item->mapToScene(QPointF(item->width(), 0)).x();
        if (right > edge + 1)
            cut << QString("%1 \"%2\" by %3 px")
                       .arg(item->objectName(), item->property("text").toString())
                       .arg(right - edge);
    }
    for (auto* child : item->childItems())
        findCut(child, edge, cut);
}
void nothingCut(Fox& fox, const std::string& where) {
    QStringList cut;
    findCut(fox.ui.window->contentItem(), 1e9, cut);
    check(cut.isEmpty(), where + " cuts off " + cut.join("; ").toStdString());
}
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    auto* prefs = ui.window->property("prefs").value<QObject*>();
    check(prefs, "Layout preferences");
    const auto sizes = [&] {
        const auto value = prefs->property("panelSizes");
        return value.canConvert<QJSValue>() ? value.value<QJSValue>().toVariant().toMap()
                                            : value.toMap();
    };
    fox.connect();
    film.setBudget(20);
    film.createShotVideo({}, "Den", "Evening snow falls.", 6, "fal.kling4");
    fox.untilMade([&] { return film.takes().size() == 1; }, "Make a take");
    ui.click("roomStory");
    ui.get("storyText")
        ->setProperty("text", "An orange fox steps into the first snow. A branch drops white flakes on "
                              "her nose. Her tracks lead home.");
    ui.click("saveStory");
    fox.settle("Save the story");
    ui.capture("story-usual");
    moves(fox, "resize-story.plan", -90, 0);
    ui.capture("story");
    ui.click("roomAssets");
    moves(fox, "resize-assets.list", 90, 0);
    ui.capture("assets");
    ui.click("roomShots");
    ui.capture("shots-usual");
    moves(fox, "resize-shots.list", 60, 0);
    moves(fox, "resize-shots.details", -80, 0);
    moves(fox, "resize-shots.takes", 0, -60);
    moves(fox, "resize-shots.words", 0, 60);
    ui.capture("shots");
    ui.click("roomGraphics");
    moves(fox, "resize-graphics.tools", -60, 0);
    ui.capture("graphics");
    ui.click("roomSound");
    moves(fox, "resize-sound.make", 60, 0);
    ui.capture("sound");
    check(sizes().size() == 8, "Remember every divider that was moved");

    // The playable screen grows and shrinks with the panels around it.
    ui.click("roomEdit");
    ui.capture("edit");
    const auto edge = [&](double share) {
        auto* timeline = ui.get("timelinePanel");
        const auto top = timeline->mapToScene(QPointF(timeline->width() / 2, -3)).toPoint();
        const auto before = timeline->height();
        const auto to = top + QPoint(0, int(ui.window->height() * share));
        QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, top);
        for (int i = 1; i <= 4; ++i) {
            QTest::mouseMove(ui.window, top + (to - top) * i / 4);
            QTest::qWait(15);
        }
        QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, to);
        QTest::qWait(60);
        return timeline->height() - before;
    };
    check(edge(-.2) > 100, "Give the timeline more room");
    ui.capture("edit-small-viewer");
    check(edge(.4) < -200, "Give the playable screen more room");
    ui.capture("edit-large-viewer");
    check(prefs->property("timelineHeight").toDouble() > 0, "Remember the timeline height");
    auto* timeline = ui.get("timelinePanel");
    QTest::mouseDClick(ui.window, Qt::LeftButton, Qt::NoModifier,
                       timeline->mapToScene(QPointF(timeline->width() / 2, -3)).toPoint());
    QTest::qWait(80);
    check(prefs->property("timelineHeight").toDouble() == 0,
          "Double-click brings the usual height back");

    // Keyboard, double-click and limits.
    ui.click("roomStory");
    auto* bar = ui.get("resize-story.plan");
    const auto wide = size(fox, "resize-story.plan");
    bar->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_Right);
    check(size(fox, "resize-story.plan") == wide - 16, "Arrow keys move the divider");
    drag(fox, "resize-story.plan", 900, 0);
    check(size(fox, "resize-story.plan") == bar->property("least").toDouble(), "A panel stays usable");
    QTest::mouseDClick(ui.window, Qt::LeftButton, Qt::NoModifier, ui.point("resize-story.plan"));
    QTest::qWait(40);
    check(size(fox, "resize-story.plan") == std::round(bar->property("standard").toDouble()) &&
              !sizes().contains("story.plan"),
          "Double-click brings the usual size back");

    // A small window has the same dividers, and nothing is pushed off the screen.
    fox.resize(1100, 700);
    for (const auto* room : {"Story", "Assets", "Shots", "Graphics", "Sound", "Edit"}) {
        ui.click((std::string("room") + room).c_str());
        ui.capture(QString("compact-") + QString(room).toLower());
    }
    // The same at the size of a small laptop window, with every panel at its usual and least width.
    fox.resize(1000, 654);
    for (const auto* room : {"Story", "Assets", "Shots", "Graphics", "Sound", "Edit"}) {
        ui.click((std::string("room") + room).c_str());
        QTest::qWait(150);
        nothingCut(fox, room);
        for (const auto* bar : {"resize-story.plan", "resize-assets.list", "resize-shots.list",
                                "resize-shots.details", "resize-graphics.tools", "resize-sound.make"})
            if (auto* divider = ui.find(bar)) {
                drag(fox, bar, divider->property("after").toBool() ? 700 : -700, 0);
                nothingCut(fox, std::string(room) + " with a narrow panel beside " + bar);
            }
    }
    QMetaObject::invokeMethod(ui.window, "toggleInspector");
    QTest::qWait(150);
    nothingCut(fox, "Edit with the Inspector");
    ui.capture("small-inspector");
    QMetaObject::invokeMethod(ui.window, "toggleInspector");
    QMetaObject::invokeMethod(ui.window, "resetLayout");
    ui.click("roomShots");
    ui.click("shapeTake");
    waitFor([&] { return !film.shaping().isEmpty(); }, "Open the take", making);
    drag(fox, "resize-shots.shape", 700, 0);
    nothingCut(fox, "Shaping a take");
    ui.click("leaveShape");
    QMetaObject::invokeMethod(ui.window, "tell", Q_ARG(QVariant, "Kept in the project bin"));
    QTest::qWait(250);
    const auto area = [&](const char* name) {
        auto* item = ui.get(name);
        return item->mapRectToScene(item->boundingRect());
    };
    ui.capture("message");
    for (const auto* name : {"generateShot", "keepTake", "insertTake"})
        for (const auto& item : ui.window->findChildren<QQuickItem*>(name))
            check(!area("toast").intersects(item->mapRectToScene(item->boundingRect())),
                  std::string("A message leaves this button in view: ") + name);
    fox.resize(1100, 700);
    ui.click("roomEdit");
    ui.click("binButton");
    QTest::qWait(400);
    moves(fox, "resize-edit.binDrawer", 80, 0);
    ui.capture("compact-bin");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    QTest::qWait(400);
    QMetaObject::invokeMethod(ui.window, "toggleInspector");
    QTest::qWait(100);
    moves(fox, "resize-edit.rail", -80, 0);
    ui.capture("compact-inspector");
    ui.click("roomShots");
    for (const auto* name : {"resize-shots.list", "resize-shots.details"})
        check(QRect(QPoint(), ui.window->size()).contains(ui.point(name)), "Dividers stay reachable");
    fox.resize(1440, 900);
    QMetaObject::invokeMethod(ui.window, "resetLayout");
    QTest::qWait(60);
    check(sizes().isEmpty(), "Reset layout forgets every size");
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "ResizeWindow", exercise);
}

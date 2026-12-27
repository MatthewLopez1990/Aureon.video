#include "FoxWindow.hpp"
#include "apps/desktop/GraphicDesk.hpp"
#include <functional>

using namespace fox_test;
namespace {
// Graphics on their own track: made from a template, by AI, moved with the mouse and changed by hand.
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    auto& desk = *studio.graphics();
    const auto settle = [&](const char* reason) {
        qApp->processEvents();
        waitFor([&] { return !studio.busy() && desk.designing().isEmpty(); }, reason);
        qApp->processEvents();
        waitFor([&] { return !studio.busy(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
    };
    const auto item = [&](int index) { return desk.items().at(index).toMap(); };
    const auto drag = [&](const char* name, QPoint grip, QPoint by, const char* shot = nullptr) {
        auto* target = ui.get(name);
        const auto from = target->mapToScene(grip).toPoint();
        QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 6; ++step)
            QTest::mouseMove(ui.window, from + by * step / 6), QTest::qWait(12);
        if (shot)
            ui.capture(shot);
        QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, from + by);
        settle("Finish the drag");
    };
    // Tools inside the editor scroll. Bring one into view and press it.
    const auto bring = [&](const char* name) {
        QTest::qWait(90); // Opening a layer scrolls to it first.
        auto* target = ui.get(name);
        auto* pane = ui.get("graphicControls")->property("contentItem").value<QQuickItem*>();
        const double at = target->mapToItem(pane, QPointF()).y() + pane->property("contentY").toDouble();
        const double most = std::max(0., pane->property("contentHeight").toDouble() - pane->height());
        pane->setProperty("contentY", std::clamp(at - pane->height() / 2, 0., most));
        QTest::qWait(30);
        return target;
    };
    const auto reach = [&](const char* name) { bring(name), ui.click(name); };
    const auto enter = [&](const char* name, const QString& text) {
        bring(name), fox.type(name, text);
        QTest::keyClick(ui.window, Qt::Key_Return);
        settle(name);
        settle(name);
    };
    check(ui.get("graphicTracks")->height() > 20, "There is a graphics track before there are graphics");
    ui.capture("empty-track");
    ui.click("addGraphic");
    waitFor([&] { return ui.window->property("room") == "Graphics"; }, "Open the Graphics room");
    ui.get("graphicPrompt");
    ui.capture("room");
    studio.player()->seek(24);
    ui.click("template-title");
    settle("Place a template");
    check(desk.items().size() == 1 && item(0)["start"] == 24 && ui.find("graphicBar0") && ui.find("graphicBox"),
          "It lands on the track and is framed on the picture");
    const auto id = item(0)["id"].toString();
    fox.type("graphicWords0", "NIGHT FOX");
    settle("Type the title");
    waitFor([&] { return item(0)["name"].toString().contains("NIGHT FOX"); }, "Words change while typing");
    settle("Type the title");
    ui.capture("title");

    // On the picture
    const auto before = desk.box(id);
    auto* box = ui.get("graphicBox");
    drag("graphicBox", {int(box->width() / 2), int(box->height() / 2)}, {-90, 60}, "dragging-on-picture");
    const auto after = desk.box(id);
    check(after["x"].toDouble() < before["x"].toDouble() - .03 && after["y"].toDouble() > before["y"].toDouble() + .03 &&
              std::abs(after["width"].toDouble() - before["width"].toDouble()) < .001,
          "Place a graphic by dragging it on the picture");
    drag("graphicCorner3", {5, 5}, {60, 40});
    check(desk.box(id)["width"].toDouble() > after["width"].toDouble() * 1.05, "Pull a corner to size it");

    // On the track
    const int start = item(0)["start"].toInt(), length = item(0)["end"].toInt() - start;
    drag("graphicBar0", {40, 10}, {-100, 0}, "dragging-on-track");
    check(item(0)["start"].toInt() < start - 5 && item(0)["end"].toInt() - item(0)["start"].toInt() == length &&
              studio.clipCount() == 1,
          "Drag a graphic along its track");
    const int moved = item(0)["start"].toInt();
    drag("graphicBar0", {3, 10}, {60, 0});
    check(item(0)["start"].toInt() > moved && item(0)["end"].toInt() == moved + length, "Pull its edge");
    ui.window->requestActivate();
    ui.click("graphicBar0");
    QTest::keyClick(ui.window, Qt::Key_D, Qt::ControlModifier);
    settle("Duplicate");
    check(desk.items().size() == 2, "Duplicate by keyboard");
    QTest::keyClick(ui.window, Qt::Key_Backspace);
    settle("Delete");
    check(desk.items().size() == 1 && studio.clipCount() == 1, "Delete removes the graphic, never the clip below");

    // Inside
    ui.click("graphicBar0");
    ui.click("graphicPart0");
    check(!desk.part().isEmpty() && ui.find("partDetails"), "Open a layer");
    ui.capture("layer");
    ui.click("graphicPart0");
    check(desk.part().isEmpty(), "Close it");
    ui.click("add-ring");
    settle("Add a layer");
    ui.click("graphicPart0");
    const auto ring = [&] { return desk.selected()["parts"].toList().last().toMap(); };
    check(ring()["shape"] == "ring" && desk.part() == ring()["id"], "The new layer is in front");
    auto* panel = ui.get("graphicControls")->property("contentItem").value<QQuickItem*>();
    QTest::qWait(150);
    panel->setProperty("contentY", panel->property("contentHeight").toDouble() - panel->height());
    ui.capture("layer-movement");
    reach("key-angle");
    settle("Keep a keyframe");
    studio.player()->seek(studio.player()->position() + 12);
    auto* turn = ui.get("part-angle");
    turn->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_Right);
    waitFor([&] { return ring()["keys"].toList().size() == 2; }, "Changing an animated setting adds a keyframe");
    settle("Keep the second keyframe");
    ui.capture("layer-keyframes");

    // From keyframe to keyframe
    const int second = studio.player()->position();
    reach("previousKey");
    check(studio.player()->position() == second - 12, "Go back to the first keyframe");
    reach("nextKey");
    check(studio.player()->position() == second, "And on to the next");
    auto* lane = bring("keyLane");
    const auto chooseMark = [&](int at) {
        for (auto* mark : lane->childItems()) {
            if (!mark->property("frame").isValid() || mark->property("frame").toInt() != at)
                continue;
            const auto center = mark->mapToScene(mark->boundingRect().center()).toPoint();
            QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, center);
            waitFor([&] { return studio.player()->position() == at; }, "Jump to the clicked key");
            return;
        }
        check(false, "Show each key in the selected layer's timing lane");
    };
    chooseMark(second - 12);
    chooseMark(second);
    auto* feel = bring("keyFeel");
    feel->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_Down);
    settle("Choose a feel");
    check(ring()["keys"].toList()[0].toMap()["ease"] == "expo" &&
              ring()["keys"].toList()[1].toMap()["ease"] == "expo",
          "One feel for all keyframes");

    // Arranging one layer
    reach("align-left");
    settle("Align");
    check(std::abs(desk.box(id, desk.part())["x"].toDouble() - .05) < .002, "Against the safe edge");
    enter("exact-left", "20");
    enter("exact-top", "12.5");
    check(std::abs(desk.box(id, desk.part())["x"].toDouble() - .2) < .002 &&
              std::abs(desk.box(id, desk.part())["y"].toDouble() - .125) < .002,
          "Type exact places");
    auto* number = bring("exact-width");
    enter("exact-width", "30");
    number->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_Up);
    QTest::keyClick(ui.window, Qt::Key_Up, Qt::ShiftModifier);
    waitFor([&] { return std::abs(ring()["w"].toDouble() - .41) < .0001; },
            "Step a number with the keys");
    settle("Step a number");
    const auto top = bring("exact-top")->property("text");
    enter("exact-top", "words");
    check(ui.get("exact-top")->property("text") == top, "Words are not a place");
    ui.capture("arrange-layer");
    enter("partName", "Halo");
    check(ring()["name"] == "Halo", "Name a layer");
    reach("motion-pop");
    settle("Move");
    check(ring()["in"].toMap()["style"] == "pop", "One press changes how a layer moves");
    reach("holdStyle");
    reach("graphicPart0");
    reach("graphicPart1");
    check(desk.part() != ring()["id"].toString() && desk.held() == "Halo", "Another layer");
    reach("wearLook");
    settle("Paste the look");
    reach("wearMotion");
    settle("Paste the movement");
    const auto worn = [&] {
        const auto rows = desk.selected()["parts"].toList();
        return rows[rows.size() - 2].toMap();
    };
    check(worn()["in"].toMap()["style"] == "pop" && worn()["fill"] == ring()["fill"],
          "It wears the style of the other");
    auto* beside = bring("alignTarget");
    beside->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_End); // The layer in front: the ring.
    reach("align-center");
    settle("Align to a layer");
    const auto middle = [&](const QString& part) {
        const auto place = desk.box(id, part);
        return place["x"].toDouble() + place["width"].toDouble() / 2;
    };
    check(std::abs(middle(worn()["id"].toString()) - middle(ring()["id"].toString())) < .002,
          "Center it on another layer");
    reach("mirrorGraphic");
    settle("Mirror");
    check(std::abs(middle(worn()["id"].toString()) - 1 + middle(ring()["id"].toString())) < .002,
          "Move it to the other side");
    reach("section-counter");
    reach("makeCounter");
    settle("Count");
    enter("count-to", "250");
    check(worn()["text"] == "{n}" && worn()["to"].toDouble() == 250, "Words become a counting number");
    ui.capture("counter");
    // Typing in a field and then picking another layer changes the one it was typed for.
    bring("exact-top");
    fox.type("exact-top", "40");
    const auto halo = desk.box(id, ring()["id"].toString());
    desk.setPart(ring()["id"].toString());
    settle("Keep what was typed");
    check(std::abs(desk.box(id, worn()["id"].toString())["y"].toDouble() - .4) < .002 &&
              desk.box(id, desk.part()) == halo,
          "Numbers belong to the layer they were typed for");
    reach("partToBack");
    settle("To the back");
    check(desk.selected()["parts"].toList().first().toMap()["name"] == "Halo", "Behind all others");
    desk.setPart({});

    // Arranging the whole graphic
    reach("align-middle");
    settle("Align everything");
    const auto everything = desk.box(id);
    check(std::abs(everything["y"].toDouble() + everything["height"].toDouble() / 2 - .5) < .002,
          "Center the whole graphic");
    reach("cascade2");
    settle("In turn");
    check(desk.selected()["parts"].toList().last().toMap()["in"].toMap()["at"].toDouble() > .7,
          "Layers arrive in turn");
    ui.capture("arrange-all");
    reach("section-timing");
    enter("exact-start", "0.5");
    enter("exact-length", "2");
    check(item(0)["start"] == 12 && item(0)["end"] == 60, "Type when it is shown");
    studio.player()->seek(24);
    reach("moveToPlayhead");
    settle("To the playhead");
    check(item(0)["start"] == 24 && item(0)["end"] == 72, "Start it at the playhead");
    reach("fitClip");
    settle("Fit the clip");
    check(item(0)["start"] == 0 && item(0)["end"] == 120, "As long as its clip");
    reach("graphicPart3");
    reach("clearKeys");
    settle("Clear the keyframes");
    check(desk.selected()["parts"].toList().first().toMap()["keys"].toList().isEmpty(),
          "No keyframes left");
    desk.setPart({});
    reach("fitFilm");
    settle("Fit");
    check(item(0)["start"] == 0 && item(0)["end"] == studio.duration(), "The whole film");
    ui.capture("timing");
    ui.click("editGraphic");
    ui.click("newGraphic");
    check(desk.selectedId().isEmpty() && ui.find("graphicPrompt"), "Back to making");

    // Finding a template
    fox.type("templateSearch", "lower third");
    auto* gallery = ui.get("graphicTemplates");
    waitFor([&] { return gallery->property("count").toInt() == 4 && ui.find("template-glass"); },
            "Find templates by purpose");
    ui.capture("search");
    QTest::mouseMove(ui.window, ui.point("template-glass"));
    ui.click("favorite-glass");
    check(desk.favorites() == QStringList{"glass"} && desk.items().size() == 1,
          "Keep a favorite without placing it");
    fox.type("templateSearch", "underwater volcano");
    ui.get("noTemplates");
    ui.capture("search-nothing");
    ui.click("designSearch");
    check(ui.get("graphicPrompt")->property("text") == "underwater volcano" &&
              gallery->property("count").toInt() == 18,
          "Nothing fits, so describe it");
    ui.click("group-favorites");
    waitFor([&] { return gallery->property("count").toInt() == 1; }, "Only favorites");
    ui.click("group-recent");
    waitFor([&] { return gallery->property("count").toInt() == 1 && ui.find("template-title"); },
            "What was used last");
    ui.click("group-all");

    // With AI
    fox.connect();
    studio.player()->seek(0);
    fox.type("graphicPrompt", "Evening snow, elegant");
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return ui.find("graphicWork") && ui.find("designProgress"); }, "Show the graphic being designed");
    ui.capture("designing");
    settle("Design");
    check(desk.items().size() == 2 && item(1)["name"] == "Evening Snow", "The design lands on the track");
    ui.capture("designed");
    fox.type("graphicChange", "Evening snow in red");
    ui.click("changeGraphic");
    settle("Change");
    check(desk.items().size() == 2 && desk.selected()["palette"].toStringList().value(2) == "#ff2030", "Change it with words");
    ui.click("newGraphic");
    ui.get("graphicPrompt")->setProperty("text", "Evening snow for the whole film");
    ui.click("designFilm");
    settle("Design the set");
    check(desk.items().size() >= 3, "A set for the whole film");
    ui.capture("whole-film");
    ui.click("roomEdit");
    ui.get("graphicBar0");
    ui.capture("edit-room");
    fox.resize(900, 610);
    ui.click("roomGraphics");
    ui.get("graphicChange");
    ui.capture("compact-selected");
    ui.click("newGraphic");
    ui.get("graphicPrompt");
    ui.capture("compact");

    // As narrow as the panel gets. Nothing may stick out.
    ui.get("graphicPrompt")->setProperty("text", "");
    ui.get("resize-graphics.tools")->setProperty("held", 300);
    auto* room = ui.get("graphicsPanel");
    fox.resize(1100, 760);
    ui.click("templateSearch");
    ui.get("templateGroup");
    ui.capture("narrow");
    const auto fits = [&](QQuickItem* root) {
        const double edge = room->mapToScene(QPointF(room->width(), 0)).x() + .5;
        std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
            if (!item->isVisible())
                return;
            if (item->width() > 0 && !item->objectName().isEmpty())
                check(item->mapToScene(QPointF(item->width(), 0)).x() <= edge,
                      "Inside the panel: " + item->objectName().toStdString());
            for (auto* child : item->childItems())
                visit(child);
        };
        visit(root);
    };
    fits(room);
    ui.click("graphicBar0");
    reach("graphicPart0");
    QTest::qWait(150);
    fits(room);
    ui.capture("narrow-layer");
    bring("motion-draw");
    ui.capture("narrow-movement");
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "GraphicsWindow", exercise);
}

#include "FoxWindow.hpp"

using namespace fox_test;
namespace {
// Everything about a shot can be changed on the shot board: its words, and the take itself.
QVariantMap take(const Fox& fox) {
    return fox.film.takes().first().toMap();
}
void drag(const Fox& fox, QPoint from, QPoint to) {
    QTest::mousePress(fox.ui.window, Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 6; ++step)
        QTest::mouseMove(fox.ui.window, from + (to - from) * step / 6, 15);
    QTest::mouseRelease(fox.ui.window, Qt::LeftButton, Qt::NoModifier, to);
}
// The filmstrip shows the take: many colors, not an empty box.
void checkStrip(Fox& fox) {
    const auto middle = fox.ui.point("shapeStrip");
    waitFor([&] {
        const auto image = fox.ui.window->grabWindow();
        QSet<QRgb> colors;
        for (int x = -60; x < 60; x += 3)
            colors.insert(image.pixel((middle + QPoint(x, 8)) * image.devicePixelRatio()));
        return colors.size() > 15;
    }, "The filmstrip shows the take");
}
void closedPanels(Fox& fox) {
    auto& ui = fox.ui;
    // Closing both work panels used to leave an empty room.
    ui.click("close-direction");
    check(!ui.find("surface-direction") && ui.get("surface-takes") && ui.get("open-direction"),
          "A closed panel leaves a tab");
    ui.capture("closed-one");
    ui.click("open-direction");
    ui.get("surface-direction");
    check(!ui.find("open-direction"), "The tab brings the panel back");
    ui.click("close-direction");
    ui.click("close-takes");
    ui.capture("closed-both");
    ui.click("showShotTools");
    check(ui.get("surface-direction") && ui.get("surface-takes") && !ui.find("open-takes"), "One button brings both back");
    ui.click("close-shots");
    ui.click("open-shots");
    ui.get("surface-shots");
}
void words(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    const auto shot = [&] { return film.shots().first().toMap(); };
    check(!ui.find("saveDirection"), "Nothing to save yet");
    fox.type("inlineDirection", "The fox trots left.");
    ui.click("detailCamera");
    ui.click("phrase-The camera slowly pushes in.");
    check(ui.get("inlineDirection")->property("text") == "The fox trots left. The camera slowly pushes in.", "Add a camera move");
    ui.click("detailCamera");
    ui.click("phrase-The camera pans left.");
    ui.click("detailLight");
    ui.click("phrase-Golden hour light.");
    check(ui.get("inlineDirection")->property("text") == "The fox trots left. The camera pans left. Golden hour light.",
          "One camera move at a time");
    ui.capture("direction");
    check(shot()["prompt"] == "The fox looks out.", "Typing saves nothing by itself");
    // Unsaved words wait while another shot is open.
    ui.click("shot1");
    check(ui.get("inlineDirection")->property("text") == "Snow falls." && !ui.find("saveDirection"), "Each shot has its own words");
    ui.click("shot0");
    ui.click("saveDirection");
    waitFor([&] { return shot()["number"] == 2 && !ui.find("saveDirection"); }, "Save a new version");
    check(shot()["prompt"] == "The fox trots left. The camera pans left. Golden hour light.", "Save the words");
    fox.type("inlineDirection", "Something else");
    ui.click("revertDirection");
    check(ui.get("inlineDirection")->property("text") == shot()["prompt"], "Put the saved words back");
}
void shaping(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    ui.click("shapeTake");
    waitFor([&] { return ui.find("shapePicture") && film.shapePlayer() && !film.shapePlayer()->picture().isNull(); }, "Open the take");
    check(!ui.find("surface-direction") && !ui.find("surface-takes"), "The take fills the room");
    checkStrip(fox);
    ui.capture("shape");
    const int frames = take(fox)["frames"].toInt();
    const int before = studio.duration();

    // Pull the start and the end.
    auto at = ui.point("shapeStart");
    drag(fox, at, at + QPoint(120, 0));
    fox.settle("Save the start");
    at = ui.point("shapeEnd");
    drag(fox, at, at - QPoint(80, 0));
    fox.settle("Save the end");
    auto shape = film.shaping()["shape"].toMap();
    check(shape["first"].toInt() > 5 && shape["end"].toInt() < frames - 5 &&
              film.shaping()["length"].toInt() == shape["end"].toInt() - shape["first"].toInt() && take(fox)["timed"].toBool(),
          "The handles trim the take");
    // The same from the keyboard.
    film.shapePlayer()->seek(10);
    QTest::keyClick(ui.window, Qt::Key_I);
    fox.settle("Save the start again");
    check(film.shaping()["shape"].toMap()["first"].toInt() == shape["first"].toInt() + 10, "I starts the take here");
    QTest::keyClick(ui.window, Qt::Key_Space);
    waitFor([&] { return film.shapePlayer()->playing() && film.shapePlayer()->position() > 3; }, "Space plays the take");
    QTest::keyClick(ui.window, Qt::Key_Space);
    check(!film.shapePlayer()->playing(), "Space stops it");

    ui.click("lookWarm");
    fox.settle("Save the look");
    check(film.shaping()["shape"].toMap()["warmth"].toDouble() > .2 && ui.get("lookWarm")->property("active").toBool(), "Wear a look");
    auto* zoom = ui.get("shape-scale");
    zoom->forceActiveFocus(Qt::TabFocusReason);
    for (int i = 0; i < 40; ++i)
        QTest::keyClick(ui.window, Qt::Key_Right);
    waitFor([&] { return fox.idle() && film.takeShape(take(fox)["id"].toString()).scale > 1.3; }, "Zoom in");
    at = ui.point("shapePicture");
    drag(fox, at, at + QPoint(30, 12));
    waitFor([&] { return fox.idle() && film.takeShape(take(fox)["id"].toString()).x > .505; }, "Drag the picture into place");
    ui.capture("shaped");
    check(studio.duration() == before, "The timeline is untouched");
    ui.click("resetFraming");
    fox.settle("Reset the framing");
    shape = film.shaping()["shape"].toMap();
    check(shape["scale"] == 1 && shape["x"] == .5 && shape["warmth"].toDouble() > .2, "Reset one part and keep the others");

    // Words go to the same sheet as before, with nothing to type twice.
    fox.type("shapeWords", "Make it dusk.");
    ui.click("shapeTweak");
    check(ui.get("tweakWords")->property("text") == "Make it dusk.", "Carry the words over");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("tweakWords"); }, "Close the sheet");

    fox.resize(900, 610);
    checkStrip(fox);
    ui.capture("shape-compact");
    ui.get("playShape");
    ui.point("shapeToEdit");
    fox.resize(1000, 654);
    ui.capture("shape-laptop");
    const int length = film.shaping()["length"].toInt(), clips = studio.clipCount();
    ui.click("shapeToEdit");
    waitFor([&] { return fox.idle() && studio.clipCount() == clips + 1; }, "Add it to the edit");
    check(studio.selectedPart()["frames"] == length && studio.selectedPart()["warmth"].toDouble() > .2 &&
              ui.window->property("room") == "Edit",
          "The clip arrives trimmed and colored");
    ui.click("roomShots");
    check(ui.get("surface-takes") && ui.get("shapeTake"), "The board is back to its panels");
    ui.capture("board-laptop");
    const auto* make = ui.get("generateShot");
    const auto* desk = make->window();
    const auto bottom = make->mapToScene(QPointF(0, make->height())).y();
    check(bottom <= desk->height() - 8, "The button that makes a take is in view on a laptop");
    const auto* scroller = ui.get("videoModel");
    while (scroller && !scroller->inherits("QQuickFlickable"))
        scroller = scroller->parentItem();
    check(scroller && scroller->mapToScene(QPointF(0, scroller->height())).y() <=
                          make->mapToScene(QPointF()).y(),
          "Shot settings scroll above that button, never under it");
}
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    film.storeShot({}, "Den", "The fox looks out.", 5, "First Snow");
    fox.settle("Add a shot");
    film.storeShot({}, "Snow", "Snow falls.", 4);
    fox.settle("Add another shot");
    film.importTake(film.shots().first().toMap()["id"].toString(), QUrl::fromLocalFile(QGuiApplication::arguments().at(1)));
    fox.settle("Add a take");
    ui.click("roomShots");
    ui.click("shot0");
    closedPanels(fox);
    words(fox);
    shaping(fox);
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "ShapeWindow", exercise);
}

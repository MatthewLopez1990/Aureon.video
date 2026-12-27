#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include "apps/desktop/ui/Surfaces.hpp"
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

using namespace ui_test;
using namespace aureon::desktop;
namespace {
void overviewColors() {
    CutOverview desk;
    desk.setSize({150, 90});
    const auto row = [](int top, QColor ink) {
        return QVariantMap{{"top", top}, {"height", 40}, {"fill", ink.darker(180)}, {"edge", ink}};
    };
    const QColor upper("#91c4ff"), lower("#68d9bc"), focus("#c6b0ff");
    desk.setProperty("rows", QVariantMap{{"V0", row(0, upper)}, {"A0", row(40, lower)}});
    desk.setProperty(
        "parts",
        QVariantList{
            QVariantMap{
                {"id", "a"}, {"audio", false}, {"lane", 0}, {"at", 0}, {"first", 0}, {"end", 95}},
            QVariantMap{
                {"id", "b"}, {"audio", true}, {"lane", 0}, {"at", 30}, {"first", 0}, {"end", 95}}});
    desk.setProperty("highlight", focus);
    desk.setProperty("selectedClip", "b");
    QImage image(150, 90, QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter painter(&image);
    desk.paint(&painter);
    painter.end();
    check(image.pixelColor(15, 8).rgb() == upper.darker(180).rgb() &&
              image.pixelColor(80, 56).rgb() == lower.darker(180).rgb(),
          "Zoomed-out picture and sound use the colors of their actual rows");
    check(image.pixelColor(30, 52).rgb() == focus.rgb() && desk.clipAt(35, 55) == "b",
          "The selection outline follows the interface palette without moving the hit area");
}
void finish(Studio& studio) {
    waitFor([&] { return !studio.busy(); }, "Finish edit", making);
    check(studio.error().isEmpty(), studio.error().toStdString());
    QTest::qWait(50);
}
QVariantMap row(Studio& studio, const QString& code) {
    for (const auto& track : studio.tracks())
        if (track.toMap()["code"] == code)
            return track.toMap();
    throw std::runtime_error("Missing track " + code.toStdString());
}
void deliver(Studio& studio, Screen ui) {
    const auto version = studio.revision();
    ui.click("exportButton");
    ui.click("openHandoff");
    ui.get("saveHandoff");
    ui.capture("handoff");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    QTest::qWait(100);
    QTemporaryDir folder;
    const auto dest = QUrl::fromLocalFile(folder.filePath("events.csv"));
    studio.writeHandoff(dest, "clips");
    finish(studio);
    QFile result(dest.toLocalFile());
    check(result.open(QIODevice::ReadOnly), "The editor wrote a clip list");
    const auto contents = result.readAll();
    check(contents.contains("V1") && contents.contains("A1"), "Both kinds of timeline events");
    studio.writeHandoff(dest, "review");
    waitFor([&] { return !studio.busy(); }, "Mismatched name refused");
    check(!studio.error().isEmpty(), "Use the correct format");
    studio.clearError();
    studio.writeHandoff(dest, "clips");
    waitFor([&] { return !studio.busy(); }, "Existing file refused");
    check(!studio.error().isEmpty() && result.seek(0) && result.readAll() == contents &&
              studio.revision() == version,
          "Existing files and the cut are unchanged");
    studio.clearError();
    QTest::qWait(100);
}
void checkPlus(Screen ui, const char* name) {
    auto* button = ui.get(name);
    auto* symbol = ui.visual(button, "glyph-plus");
    check(symbol && symbol->isVisible(), "A visible plus is present on each add-track button");
    const auto image = ui.window->grabWindow();
    const auto middle = symbol->mapToScene(symbol->boundingRect().center()) * image.devicePixelRatio();
    const auto lit = [&](int dx, int dy) {
        const auto at = (middle + QPointF(dx, dy) * image.devicePixelRatio()).toPoint();
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (image.pixelColor(at.x() + i, at.y() + j).lightness() > 90)
                    return true;
        return false;
    };
    check(lit(-3, 0) && lit(3, 0) && lit(0, -3) && lit(0, 3) && !lit(-4, -4),
          "Both strokes of the plus are painted inside the button");
}
void exercise(Studio& studio, Screen ui) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Open the workspace");
    ui.click("trySample");
    finish(studio);
    checkPlus(ui, "addVideoTrack");
    checkPlus(ui, "addAudioTrack");
    deliver(studio, ui);
    const auto id = studio.selectedSourceId();
    const auto base = studio.revision();
    ui.click("addVideoTrack");
    finish(studio);
    check(studio.tracks().size() == 3 && studio.revision() == base + 1 &&
              !row(studio, "V2")["clips"].toInt(),
          "Video plus adds an empty track in one undo step");
    ui.click("addAudioTrack");
    finish(studio);
    check(studio.tracks().size() == 4 && studio.clipCount() == 1 && studio.duration() == 240,
          "Adding a sound track leaves the film unchanged");
    studio.undo();
    finish(studio);
    check(studio.tracks().size() == 3, "Undo just A2");
    studio.redo();
    finish(studio);
    ui.click("trackOptionsV2");
    ui.get("trackName")->setProperty("text", "Cutaways");
    ui.click("trackColor4");
    ui.capture("track-options");
    ui.click("saveTrack");
    finish(studio);
    check(row(studio, "V2")["label"] == "Cutaways" && row(studio, "V2")["color"] == 4,
          "Track label and color appear immediately");
    check(ui.find("trackLabelV2") && ui.get("trackLabelV2")->property("text") == "Cutaways",
          "See the video label without expanding a track");
    studio.labelTrack(true, 0, "Dialogue", 3);
    finish(studio);
    auto* title = ui.get("trackLabelA1");
    const auto titleArea = title->mapRectToScene(title->boundingRect());
    const auto* options = ui.get("trackOptionsA1");
    const auto buttonArea = options->mapRectToScene(options->boundingRect());
    check(titleArea.bottom() <= buttonArea.top() + 1 && buttonArea.height() >= 20,
          "A normal-height sound lane shows its name above usable controls");
    studio.player()->seek(48);
    studio.placeOnTracks(id, 12, 24, 1, 1);
    finish(studio);
    check(studio.selectedPart()["videoLane"] == 1 && studio.selectedPart()["audioLane"] == 1 &&
              studio.selectedPart()["at"] == 48 && studio.clipCount() == 2,
          "Targeted placement links V2 to A2");
    ui.click("trackOptionsV2");
    check(!ui.find("removeTrack"), "An occupied track cannot be deleted");
    ui.click("shiftTrackDown");
    finish(studio);
    check(row(studio, "V1")["label"] == "Cutaways" && studio.selectedPart()["videoLane"] == 0 &&
              studio.selectedPart()["audioLane"] == 1,
          "Picture changes layers without touching the attached audio");
    ui.capture("track-stack");
    studio.undo();
    finish(studio);
    studio.undo();
    finish(studio);
    studio.placeOnTracks(id, 12, 24, -1, 1);
    finish(studio);
    check(!studio.selectedPart()["picture"].toBool() && studio.selectedPart()["audioLane"] == 1,
          "Place only the soundtrack on an exact track");
    studio.placeOnTracks(id, 0, 24, 1, -1);
    finish(studio);
    check(!studio.selectedPart()["sound"].toBool() && studio.selectedPart()["videoLane"] == 1,
          "Place only the selected picture");
    w->resize(990, 680);
    QTest::qWait(100);
    ui.click("addVideoTrack");
    finish(studio);
    ui.click("trackOptionsV3");
    ui.click("removeTrack");
    finish(studio);
    check(studio.tracks().size() == 4 && studio.clipCount() == 3, "Remove blank V3 in a compact window");
    for (int i = 0; i < 9; ++i) {
        ui.click("addAudioTrack");
        finish(studio);
    }
    ui.capture("track-stack-compact");
    auto* lanes = ui.get("lanes");
    const auto location = ui.point("trackOptionsA11");
    check(lanes->property("contentY").toReal() > 0 && location.y() < w->height() &&
              location.y() > lanes->mapToScene({0, 30}).y(),
          "Last added audio lane scrolls into view");
    // Scrolling the timeline must not paint out-of-view header glyphs over the monitor.
    const auto* monitor = ui.get("videoFrame");
    const auto pictureArea = monitor->mapRectToScene(monitor->boundingRect()).toAlignedRect();
    const QRect area(18, pictureArea.top() + 35, w->width() - 36, pictureArea.height() - 70);
    const auto inspect = [&] {
        QTest::qWait(120);
        const auto image = w->grabWindow();
        const auto ratio = image.devicePixelRatio();
        return image.copy(QRect(area.topLeft() * ratio, area.size() * ratio));
    };
    const auto atEnd = inspect();
    // Golden Hour has a dark pillarbox to the left of its image at this window shape.
    const int edge = (w->width() - qRound(16.0 / 9.0 * pictureArea.height())) / 2 - area.x() - 8;
    check(edge > 150, "Pillarbox available to inspect");
    for (int y = 0; y < atEnd.height(); ++y)
        for (int x = 0; x < qRound(edge * atEnd.devicePixelRatio()); ++x)
            check(atEnd.pixelColor(x, y).lightness() < 60, "Track icons leaked into the viewer");
    const auto bottom = lanes->property("contentY");
    lanes->setProperty("contentY", 0);
    const auto atStart = inspect();
    check(!atStart.isNull() && atStart == atEnd, "Scrolled tracks stay out of the viewer");
    lanes->setProperty("contentY", bottom);
    QTest::qWait(80);
    ui.click("trackOptionsA11");
    ui.click("removeTrack");
    finish(studio);
    check(studio.tracks().size() == 12, "Double-digit lane is actionable");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("TrackDesk");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio(
            {args.at(1), temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/prefs.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        overviewColors();
        exercise(studio, {window, args.at(2)});
    });
}

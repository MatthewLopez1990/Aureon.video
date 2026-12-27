#include "Screen.hpp"
#include "apps/desktop/GraphicDesk.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <cmath>

using namespace ui_test;
using namespace aureon::desktop;

namespace {
QRectF bounds(const QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect());
}
QImage flipped(const QImage& picture) {
    return picture.transformed(QTransform::fromScale(-1, 1));
}

// Average color difference, 0 to 255, between part of the window and the same part of a picture that
// covers `whole`.
double difference(const QImage& window, QRectF part, const QImage& picture, QRectF whole) {
    double sum = 0;
    int count = 0;
    for (double y = part.top() + 4; y < part.bottom() - 4; y += 5)
        for (double x = part.left() + 4; x < part.right() - 4; x += 5) {
            // Match the center of the destination pixel, including when the
            // picture has a fractional inset after a panel resize.
            const QPoint pixel{int(x), int(y)};
            const QPoint at(int((pixel.x() + .5 - whole.left()) / whole.width() * picture.width()),
                            int((pixel.y() + .5 - whole.top()) / whole.height() * picture.height()));
            if (!picture.valid(at) || !window.valid(pixel))
                continue;
            const auto a = window.pixelColor(pixel), b = picture.pixelColor(at);
            sum += (std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) +
                    std::abs(a.blue() - b.blue())) /
                   3.;
            ++count;
        }
    check(count > 100, "Compare a visible part of the picture");
    return sum / count;
}

struct Monitor {
    Studio& studio;
    Screen ui;
    Transport& player = *studio.player();

    void seek(int frame) {
        player.seek(frame);
        waitFor([&] { return player.presented() == frame; }, "Show the requested frame");
    }
    void settle(const char* reason) {
        QTest::qWait(30);
        waitFor([&] { return !studio.busy(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    void key(Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::keyClick(ui.window, code, modifiers);
        QTest::qWait(30);
    }
    // One change in the review panel, which is closed again so the picture can be seen.
    void review(const char* name) {
        ui.click("reviewButton");
        ui.click(name);
        if (ui.find("reviewPanel"))
            ui.click("closeReview");
        waitFor([&] { return !ui.find("reviewPanel"); }, "Close the review panel");
    }
    QString time() { return ui.get("positionLabel")->property("text").toString(); }
    void type(const QString& value, Qt::Key finish = Qt::Key_Return) {
        ui.click("positionLabel");
        auto* field = ui.get("timeEntry");
        auto* window = field->window();
        waitFor([&] { return field->hasActiveFocus(); }, "Type straight away");
        for (const auto c : value)
            QTest::keyClick(window, c.toLatin1());
        QTest::keyClick(window, finish);
        QTest::qWait(30);
    }
    QImage grab() {
        QTest::qWait(120);
        return ui.window->grabWindow();
    }
    QRectF canvas() { return bounds(ui.get("reviewCanvas")); }
};

void checkDefaults(Monitor m) {
    for (auto name : {"titleSafe", "thirds", "centerMark", "diagonals", "cropGuide", "compareBar",
                      "wipeHandle", "zoomBadge", "clipInfo", "reviewScrub", "timeEntry"})
        check(!m.ui.find(name), std::string("Off until asked for: ") + name);
    check(m.time() == "00:00:00:00", "Timecode by default");
    for (int height : {900, 901, 650, 810}) {
        m.ui.window->resize(1440, height);
        const auto image = m.grab();
        const auto shown = m.canvas();
        const auto monitor = bounds(m.ui.get("videoFrame"));
        check(QLineF(shown.center(), monitor.center()).length() < .01,
              "Review guides use the exact center of the displayed frame");
        check(difference(image, shown, m.player.picture(), shown) < 6, "The whole frame is shown");
    }
}

void checkTime(Monitor m) {
    const auto goes = [&](const char* typed, int frame) {
        m.type(typed);
        check(m.player.position() == frame && !m.ui.find("timeEntry"),
              std::string("Typing ") + typed + " goes to frame " + std::to_string(frame) + ", not " +
                  std::to_string(m.player.position()));
    };
    goes("00:00:04:00", 96);
    goes("+12", 108);
    goes("-1:00", 84);
    goes("2.5s", 60);
    goes("77f", 77);
    goes("312", 84); // Digits fill a timecode from the right.
    goes("+99:00:00:00", 239);
    goes("-9999f", 0);
    m.seek(50);
    const int clips = m.studio.clipCount();
    m.type("4:00s:"); // The letter S splits a clip when nobody is typing.
    check(m.ui.find("timeEntry") && m.player.position() == 50 && m.studio.clipCount() == clips,
          "A time that makes no sense goes nowhere");
    QTest::keyClick(m.ui.window, Qt::Key_Escape);
    waitFor([&] { return !m.ui.find("timeEntry"); }, "Escape leaves the field");
    m.key(Qt::Key_Right);
    check(m.player.position() == 51, "The arrow keys step frames again");

    m.review("unit-frames");
    check(m.time() == "51", "Frame numbers");
    goes("120", 120);
    m.review("unit-seconds");
    check(m.time() == "5.000 s", "Seconds");
    goes("3", 72);
    m.review("unit-timecode");
    m.ui.click("durationLabel");
    check(m.ui.get("durationLabel")->property("text").toString() == "−00:00:06:23", "Time left");
    m.ui.click("durationLabel");
    check(m.ui.get("durationLabel")->property("text").toString() == "00:00:10:00", "Duration");
}

void checkGuides(Monitor m) {
    const auto check93 = [&](const char* shape) {
        const auto canvas = m.canvas();
        check(std::abs(canvas.width() / canvas.height() - m.studio.canvasRatio()) < .01,
              std::string("Guides follow the finished shape: ") + shape);
        const auto title = bounds(m.ui.get("titleSafe"));
        check(std::abs(title.width() / canvas.width() - .9) < .005 &&
                  std::abs(title.height() / canvas.height() - .9) < .005 &&
                  std::abs(title.center().x() - canvas.center().x()) < 1,
              std::string("Title safe is 90% of the frame: ") + shape);
    };
    m.seek(96);
    for (auto name : {"guide-safe", "guide-thirds", "guide-center", "guide-diagonals"})
        m.review(name);
    check93("wide");
    for (auto name : {"thirds", "centerMark", "diagonals"})
        check(m.ui.find(name), name);
    m.ui.capture("guides");
    m.review("crop-9:16");
    auto crop = bounds(m.ui.get("cropGuide"));
    auto canvas = m.canvas();
    check(std::abs(crop.width() / crop.height() - 9 / 16.) < .01 &&
              std::abs(crop.height() - canvas.height()) < 1,
          "A vertical crop inside a wide frame");
    m.review("guide-thirds");
    m.review("guide-diagonals");
    const auto window = m.grab();
    const QRectF outside(canvas.left(), canvas.top(), crop.left() - canvas.left(), canvas.height());
    check(difference(window, outside, m.player.picture(), canvas) > 25, "What the crop loses is dimmed");
    m.ui.capture("vertical-crop");
    m.review("crop-2.39:1");
    crop = bounds(m.ui.get("cropGuide"));
    check(std::abs(crop.width() / crop.height() - 2.39) < .02 &&
              std::abs(crop.width() - canvas.width()) < 1,
          "A widescreen crop");

    m.studio.setFrame(9, 16, false);
    m.settle("Vertical film");
    check93("tall");
    m.studio.undo();
    m.settle("Wide film");
    m.review("resetReview");
    check(!m.ui.find("titleSafe") && !m.ui.find("cropGuide"), "Reset clears every guide");
}

void checkCompare(Monitor m) {
    m.seek(0);
    const auto first = m.player.picture().copy();
    m.key(Qt::Key_H);
    m.ui.get("compareBar");
    m.seek(200);
    const auto now = m.player.picture().copy();
    const auto shown = m.canvas();
    const QRectF everything(0, 0, now.width(), now.height());
    check(difference(first, everything, now, everything) > 12, "The two moments look different");
    // The controls lie on top of the picture's upper edge.
    const auto part = [&](double from, double to) {
        return QRectF(shown.left() + shown.width() * from, shown.top() + shown.height() * .25,
                      shown.width() * (to - from), shown.height() * .7);
    };
    const auto shows = [&](double from, double to, const QImage& picture, const char* reason) {
        const auto off = difference(m.grab(), part(from, to), picture, shown);
        check(off < 6, std::string(reason) + ", off by " + std::to_string(off));
    };
    shows(0, .47, first, "The held frame is left of the wipe");
    shows(.53, 1, now, "The playhead is right of the wipe");
    m.ui.capture("wipe");
    const auto grip = m.ui.point("wipeHandle");
    QTest::mousePress(m.ui.window, Qt::LeftButton, Qt::NoModifier, grip);
    for (int i = 1; i <= 5; ++i)
        QTest::mouseMove(m.ui.window, grip + QPoint(int(shown.width() * .3 * i / 5), 0), 12);
    QTest::mouseRelease(m.ui.window, Qt::LeftButton, Qt::NoModifier,
                        grip + QPoint(int(shown.width() * .3), 0));
    shows(0, .77, first, "Drag the wipe over the picture");
    check(!m.player.playing(), "Dragging the wipe does not start playback");
    m.key(Qt::Key_X);
    shows(0, 1, first, "X shows only the held frame");
    m.key(Qt::Key_X);
    m.ui.click("compare-mix");
    const auto blend = m.grab();
    check(difference(blend, part(0, 1), first, shown) > 4 &&
              difference(blend, part(0, 1), now, shown) > 4,
          "Mix shows both");
    m.ui.click("compare-side");
    m.grab();
    const auto held = bounds(m.ui.get("heldFrame")), live = bounds(m.ui.get("videoFrame"));
    check(!held.intersects(live.adjusted(1, 1, -1, -1)) && std::abs(held.width() - live.width()) < 1.5,
          "Side by side, both at the same size");
    m.ui.capture("side-by-side");
    m.ui.click("goToHeld");
    waitFor([&] { return m.player.presented() == 0; }, "Return to where the frame was held");
    m.ui.click("dropHeld");
    check(!m.ui.find("compareBar") && !m.ui.find("heldFrame"), "Stop comparing");
    check(std::abs(m.canvas().width() - shown.width()) < 1,
          "The picture has the monitor to itself again");

    // Held while playing: the frame on screen and its label must agree.
    m.ui.click("playButton");
    waitFor([&] { return m.player.position() > 20; }, "Playing");
    m.key(Qt::Key_H);
    m.ui.get("compareBar");
    check(!m.player.playing() && m.ui.get("goToHeld")->property("text").toString() ==
                                     m.studio.timecode(m.player.position()),
          "Holding stops on the frame that is held");
    m.ui.click("dropHeld");
}

void checkZoom(Monitor m) {
    m.seek(96);
    const auto fit = m.canvas(), monitor = bounds(m.ui.get("videoFrame"));
    const auto picture = m.player.picture().copy();
    const QPointF spot(fit.left() + fit.width() * .75, fit.top() + fit.height() * .25);
    // Far enough to fill the monitor. Before that, the empty sides close first.
    QWheelEvent wheel(spot, m.ui.window->mapToGlobal(spot), {}, {0, 480}, Qt::NoButton,
                      Qt::ControlModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(m.ui.window, &wheel);
    const auto near = m.canvas();
    check(near.width() > fit.width() * 1.2, "Zoom with the wheel");
    check(std::abs((spot.x() - near.left()) / near.width() - .75) < .01 &&
              std::abs((spot.y() - near.top()) / near.height() - .25) < .01,
          "The point under the pointer stays put");
    m.ui.click("zoomBadge");
    check(std::abs(m.canvas().width() - fit.width()) < 1, "The badge returns to the whole picture");

    m.review("zoom-4");
    const auto close = m.canvas();
    check(std::abs(close.width() / fit.width() - 4) < .02, "Four times closer");
    check(difference(m.grab(), fit.adjusted(20, 40, -20, -40), picture, close) < 6,
          "Magnified picture lines up with its frame");
    m.ui.capture("zoomed");
    const auto from = fit.center().toPoint();
    QTest::mousePress(m.ui.window, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 6; ++i)
        QTest::mouseMove(m.ui.window, from + QPoint(-20 * i, -10 * i), 12);
    QTest::mouseRelease(m.ui.window, Qt::LeftButton, Qt::NoModifier, from + QPoint(-120, -60));
    const auto moved = m.canvas();
    check(moved.left() < close.left() - 60 && moved.top() < close.top() - 20 && !m.player.playing(),
          "Drag to look around without starting playback");
    for (int i = 0; i < 30; ++i) {
        QWheelEvent pan(QPointF(from), m.ui.window->mapToGlobal(QPointF(from)), {}, {-600, -600},
                        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(m.ui.window, &pan);
    }
    check(std::abs(m.canvas().right() - monitor.right()) < 2 &&
              std::abs(m.canvas().bottom() - monitor.bottom()) < 2,
          "The view stops at the edge of the picture");
    m.key(Qt::Key_Z);
    check(std::abs(m.canvas().width() - fit.width()) < 1, "Z returns to the whole picture");
    m.key(Qt::Key_Z);
    check(std::abs(m.canvas().width() / fit.width() - 2) < .02, "Z looks closer");
    m.key(Qt::Key_Z);

    m.review("mirror");
    check(difference(m.grab(), fit, flipped(picture), fit) < 6, "Mirror the picture");
    m.review("mirror");
}

void checkGraphics(Monitor m) {
    auto& desk = *m.studio.graphics();
    m.seek(24);
    m.ui.click("addGraphic");
    waitFor([&] { return m.ui.window->property("room") == "Graphics"; }, "Open Graphics");
    m.ui.click("template-title");
    m.settle("Place a title");
    const auto id = desk.items().first().toMap()["id"].toString();
    const auto lined = [&](const char* reason) {
        const auto place = desk.box(id);
        const auto canvas = m.canvas(), box = bounds(m.ui.get("graphicBox"));
        const double x = (place["x"].toDouble() + place["width"].toDouble() / 2) * canvas.width();
        const double y = (place["y"].toDouble() + place["height"].toDouble() / 2) * canvas.height();
        check(std::abs(box.center().x() - canvas.left() - x) < 1.5 &&
                  std::abs(box.center().y() - canvas.top() - y) < 1.5,
              reason);
    };
    lined("The box surrounds the graphic");
    m.key(Qt::Key_Z);
    lined("The box follows the zoomed picture");
    const auto before = desk.box(id);
    const auto grip = m.ui.point("graphicBox");
    const double wide = m.canvas().width();
    QTest::mousePress(m.ui.window, Qt::LeftButton, Qt::NoModifier, grip);
    for (int i = 1; i <= 6; ++i)
        QTest::mouseMove(m.ui.window, grip + QPoint(15 * i, 0), 12);
    QTest::mouseRelease(m.ui.window, Qt::LeftButton, Qt::NoModifier, grip + QPoint(90, 0));
    m.settle("Move the title while zoomed");
    check(std::abs(desk.box(id)["x"].toDouble() - before["x"].toDouble() - 90 / wide) < .01,
          "A graphic moves as far as the pointer while zoomed");
    m.ui.capture("graphics-zoomed");
    m.key(Qt::Key_Z);
    m.studio.undo();
    m.settle("Undo the move");
    m.studio.undo();
    m.settle("Undo the title");
    m.ui.click("roomEdit");
    m.settle("Back to Edit");
}

void checkPlayback(Monitor m) {
    m.seek(100);
    m.key(Qt::Key_I);
    m.seek(111);
    m.key(Qt::Key_O);
    m.review("loop");
    m.seek(104);
    int lowest = 240, highest = 0, rounds = 0, last = 104;
    const auto watch = QObject::connect(&m.player, &Transport::moved, [&] {
        const int at = m.player.position();
        lowest = std::min(lowest, at), highest = std::max(highest, at);
        rounds += at < last;
        last = at;
    });
    m.ui.click("playButton");
    waitFor([&] { return rounds >= 2; }, "Repeat the marked range");
    check(m.player.playing() && lowest == 100 && highest <= 112, "Stay between In and Out");
    m.ui.click("playButton");
    QTest::qWait(150);
    check(!m.player.playing(), "Pause ends the loop");
    m.key(Qt::Key_X, Qt::AltModifier);
    m.seek(230);
    rounds = 0;
    m.ui.click("playButton");
    waitFor([&] { return rounds >= 1 && m.player.playing() && m.player.position() < 60; },
            "Without a range the film starts over");
    m.ui.click("playButton");
    QObject::disconnect(watch);
    m.review("loop");

    m.seek(48);
    m.review("clip-info");
    const auto info = m.ui.get("clipInfo")->property("text").toString();
    check(info.contains("Golden Hour") && info.contains("48"),
          "Name the clip and frame: " + info.toStdString());
    m.studio.toggleTrack(false, 0, "mute");
    m.settle("Hide the picture");
    waitFor([&] { return m.ui.get("clipInfo")->property("text").toString().contains("No picture"); },
            "The monitor never names a hidden track as the visible clip");
    m.studio.undo();
    m.settle("Restore picture");
    m.review("clip-info");
    m.review("addReviewMarker");
    m.settle("Add a marker");
    check(m.studio.hasMarker(48), "Mark a moment for later");
    m.seek(10);
    m.review("nextMarker");
    check(m.player.position() == 48, "Go to a marker");
}

void checkScrub(Monitor m, const char* where) {
    const auto bar = bounds(m.ui.get("reviewScrub"));
    auto* window = m.ui.get("reviewScrub")->window();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, bar.center().toPoint());
    waitFor([&] { return std::abs(m.player.position() - 120) <= 1; },
            (std::string("Scrub without a timeline: ") + where).c_str());
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, bar.center().toPoint());
    QTest::mouseMove(window, QPoint(int(bar.right()) + 40, int(bar.center().y())), 12);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        QPoint(int(bar.right()) + 40, int(bar.center().y())));
    check(m.player.position() == 239, "Scrub to the last frame");
}

// Every control is on screen and none covers another.
void checkFits(Monitor m, const char* where) {
    QQuickWindow* window = m.ui.get("reviewButton")->window();
    QList<QRectF> places;
    for (auto name : {"positionLabel", "previousFrame", "playButton", "nextFrame", "frameShape",
                      "muteViewer", "reviewButton", "focusViewer"}) {
        auto* item = m.ui.find(name);
        if (!item)
            continue;
        const auto place = bounds(item);
        check(QRectF(QPointF(), window->size()).contains(place),
              std::string(name) + " is on screen: " + where);
        for (const auto& other : places)
            check(!other.adjusted(.5, .5, -.5, -.5).intersects(place),
                  std::string(name) + " has its own space: " + where);
        places << place;
    }
    check(places.size() >= 5, "Compact essentials");
    m.ui.click("reviewButton");
    const auto panel = bounds(m.ui.get("reviewPanel"));
    check(QRectF(QPointF(), window->size()).contains(panel), std::string("Review tools fit: ") + where);
    QTest::qWait(120);
    check(window->grabWindow().save(m.ui.output + "/review-" + where + ".png"), "Capture review tools");
    m.ui.click("closeReview");
    waitFor([&] { return !m.ui.find("reviewPanel"); }, "Close review tools");
}

void checkWindows(Monitor m) {
    auto* w = m.ui.window;
    checkFits(m, "docked");
    m.key(Qt::Key_F);
    checkScrub(m, "focus");
    checkFits(m, "focus");
    m.ui.capture("focus");
    m.key(Qt::Key_F);
    waitFor([&] { return !m.ui.find("reviewScrub"); }, "The timeline takes over again");
    w->resize(w->minimumSize());
    QTest::qWait(150);
    checkFits(m, "compact");
    m.key(Qt::Key_H);
    m.seek(30);
    const auto view = bounds(m.ui.get("videoFrame")), bar = bounds(m.ui.get("compareBar"));
    check(bar.left() >= view.left() && bar.right() <= view.right(),
          "Compare controls fit a small monitor");
    m.ui.capture("compact-compare");
    m.ui.click("dropHeld");
    w->resize(1440, 900);
    m.review("guide-thirds");
    m.ui.click("detachViewer");
    auto* second = w->findChild<QQuickWindow*>("floating-viewer");
    waitFor([&] { return second && second->isVisible() && m.ui.get("videoFrame")->window() == second; },
            "A second window");
    check(m.ui.get("thirds")->window() == second, "Guides move with the picture");
    checkScrub(m, "floating");
    second->resize(second->minimumSize());
    QTest::qWait(150);
    checkFits(m, "floating");
    second->requestActivate();
    waitFor([&] { return second->isActive(); }, "Use the second window");
    QTest::keyClick(second, Qt::Key_H);
    m.ui.get("compareBar");
    m.type("1:00");
    check(m.player.position() == 24, "Type a time in the second window");
    w->requestActivate();
    waitFor([&] { return w->isActive(); }, "Use the main window");
    m.key(Qt::Key_X);
    check(m.ui.get("compare-held")->property("active").toBool(), "Compare from the main window");
    second->close();
    waitFor([&] { return m.ui.get("videoFrame")->window() == w; }, "Dock again");
    check(m.ui.find("compareBar") && m.ui.find("thirds"), "The review carries on after docking");
}

void checkProjects(Monitor m) {
    m.key(Qt::Key_H);
    m.ui.get("compareBar");
    m.ui.click("projectsButton");
    waitFor([&] { return !m.studio.editing(); }, "Close the project");
    m.ui.click("newProject");
    m.ui.click("createProject");
    waitFor([&] { return m.studio.editing() && !m.studio.busy(); }, "Another project");
    check(!m.ui.find("compareBar"), "A held frame stays with its own project");
}

struct Section {
    const char* name;
    void (*run)(Monitor);
    bool changesFilm;
};
constexpr Section sections[] = {
    {"defaults", checkDefaults, false}, {"time", checkTime, false},
    {"compare", checkCompare, false},   {"zoom", checkZoom, false},
    {"guides", checkGuides, true},      {"graphics", checkGraphics, true},
    {"playback", checkPlayback, true},  {"windows", checkWindows, false},
    {"projects", checkProjects, true},
};

// Every section starts from its own fresh project, so they can run apart and at the same time.
void exercise(const Section& section, const QStringList& args) {
    QTemporaryDir temp;
    check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
    Studio studio(
        {args.at(1), temp.filePath("Movies"), temp.filePath("Cache"), temp.filePath("prefs.ini")});
    QQmlApplicationEngine engine;
    auto* window = openWindow(engine, studio);
    check(window, "Load the editor");
    const Monitor m{studio, {window, args.at(2)}};
    window->resize(1440, 900);
    waitFor([&] { return window->isExposed(); }, "Expose the editor");
    window->requestActivate();
    m.studio.trySample();
    waitFor([&] { return studio.ready() && studio.player()->presented() == 0; }, "Open the sample",
            making);
    studio.player()->setMuted(true);
    const auto revision = studio.revision();
    section.run(m);
    check(section.changesFilm || studio.revision() == revision, "Reviewing never changes the film");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("MonitorWindow");
    return runTests([&] {
        const auto args = app.arguments();
        const auto only = args.value(3); // Name a section to run it alone.
        int ran = 0;
        for (const auto& section : sections)
            if (only.isEmpty() || only == section.name) {
                exercise(section, args);
                ++ran;
            }
        check(ran > 0, "Unknown section");
    });
}

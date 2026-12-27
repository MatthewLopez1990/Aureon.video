#include "Performance.hpp"
#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QElapsedTimer>
#include <QQmlApplicationEngine>
#include <QRandomGenerator>
#include <QSGRendererInterface>
#include <QTemporaryDir>
#include <QTextStream>
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace aureon::desktop;
using ui_test::Screen;
using ui_test::waitFor;

namespace {
using namespace performance;
void recentOpens(Studio& studio, Screen ui) {
    Samples opens{"Open recent to first picture", {}};
    for (int i = 0; i < 30; ++i) {
        studio.closeProject();
        waitFor([&] { return !studio.editing() && !studio.busy(); }, "Return to projects");
        auto at = ui.point("recent0");
        Trace trace(ui.window, studio, 0);
        trace.begin();
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, at);
        trace.collect(nullptr, &opens);
        check(studio.ready() && studio.duration() == 240, "Reopen the same source");
    }
    opens.print();
}

void seeks(Studio& studio, Screen ui, QRandomGenerator& random) {
    Samples feedback{"Scrub to playhead", {}}, image{"Scrub to correct picture", {}};
    auto* clip = ui.get("videoClip");
    const auto rulerY = ui.point("timelineRuler").y();
    auto* line = ui.get("playhead");
    for (int i = 0; i < 100; ++i) {
        const int current = studio.player()->position();
        const int frame = (current + 1 + int(random.bounded(239))) % 240;
        // A graphics lane can sit between V1 and the ruler. Use the real ruler height.
        const auto x = clip->mapToScene(QPointF(clip->width() * frame / 240., 0)).x();
        const QPoint at(qRound(x), rulerY);
        Trace trace(ui.window, studio, frame);
        trace.listen(line, &QQuickItem::xChanged);
        trace.begin();
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, at);
        check(studio.player()->position() == frame, "Correct playhead destination");
        trace.collect(&feedback, &image);
        const auto picture = studio.player()->picture();
        int actual = 0;
        for (int bit = 0; bit < 8; ++bit)
            actual = 2 * actual + (picture.pixelColor(1084 + 20 * bit, 674).green() > 170);
        check(actual == frame, "Wrong sought frame ID");
    }
    feedback.print();
    image.print();
}

void drag(Studio& studio, Screen ui, QRandomGenerator& random) {
    Samples edge{"Move trim edge to outline", {}};
    auto* clip = ui.get("videoClip");
    const auto right = ui.point("trimEnd");
    const auto unit = clip->width() / 240.;
    QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, right);
    int previous = 0;
    for (int i = 0; i < 100; ++i) {
        const int offset = i == 99 ? 48 : 2 + (previous + int(random.bounded(135))) % 136;
        if (offset == previous) {
            --i;
            continue;
        }
        const auto point = right - QPoint(qRound(unit * offset), 0);
        Trace trace(ui.window, studio, 239 - offset);
        trace.listen(clip, &QQuickItem::widthChanged);
        trace.begin();
        QTest::mouseMove(ui.window, point, 1);
        trace.collect(&edge, nullptr);
        check(studio.revision() == 1 && qAbs(clip->width() - (240 - offset) * unit) < .1,
              "Drag is a visual preview of one correct edit");
        previous = offset;
    }
    QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, right - QPoint(qRound(unit * 48), 0));
    waitFor([&] { return !studio.busy() && studio.duration() == 192; }, "Trim committed on release");
    edge.print();
}

void selection(Studio& studio, Screen ui) {
    Samples select{"Click to selection outline", {}};
    auto* clip = ui.get("videoClip");
    for (int i = 0; i < 100; ++i) {
        const bool wasSelected = studio.selected();
        const auto at =
            clip->mapToScene(QPointF(wasSelected ? clip->width() + 40 : 50, clip->height() * .5))
                .toPoint();
        Trace trace(ui.window, studio, -1);
        trace.listen(&studio, &Studio::changed);
        trace.begin();
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, at);
        check(studio.selected() != wasSelected, "Selection toggled");
        trace.collect(&select, nullptr);
    }
    select.print();
}

void fullPlayback(Studio& studio, Screen ui) {
    auto* player = studio.player();
    player->seek(0);
    waitFor([&] { return player->presented() == 0; }, "Go to head");
    QTest::qWait(80);
    struct Counter {
        std::atomic<int> synced{-1}, latest{0}, frames{0}, last{-1};
    };
    auto counter = std::make_shared<Counter>();
    QObject lifetime;
    bool device = false;
    QObject::connect(player, &Transport::pictureChanged, &lifetime,
                     [player, counter] { counter->latest = player->presented(); });
    QObject::connect(player, &Transport::stateChanged, &lifetime,
                     [player, &device] { device |= player->audible(); });
    QObject::connect(
        ui.window, &QQuickWindow::beforeSynchronizing, &lifetime,
        [counter] { counter->synced = counter->latest.load(); }, Qt::DirectConnection);
    QObject::connect(
        ui.window, &QQuickWindow::frameSwapped, &lifetime,
        [counter] {
            const auto frame = counter->synced.load();
            if (frame > counter->last) {
                counter->last = frame;
                ++counter->frames;
            }
        },
        Qt::DirectConnection);
    QElapsedTimer timer;
    timer.start();
    ui.click("playButton");
    check(player->playing(), "Playback started");
    waitFor([&] { return !player->playing() && counter->last == 191; }, "Hold frame 191 at the end");
    qInfo() << "Eight-second playback from button press" << timer.elapsed()
            << "ms. Distinct frames submitted" << counter->frames.load() << "/ 192. Audio clock observed"
            << device;
}

void run(Screen ui, Studio& studio) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Expose native window");
    QTest::qWait(150);
    qInfo() << "Backend" << w->rendererInterface()->graphicsApi() << "window" << w->size() << "scale"
            << w->devicePixelRatio();
    QElapsedTimer preparation;
    preparation.start();
    studio.trySample();
    waitFor([&] { return studio.player()->presented() == 0; }, "Prepare first frame");
    qInfo() << "First ingest and preview (no cache)" << preparation.elapsed() << "ms";
    QRandomGenerator random(20261219);
    recentOpens(studio, ui);
    seeks(studio, ui, random);
    drag(studio, ui, random);
    selection(studio, ui);
    fullPlayback(studio, ui);
    check(studio.error().isEmpty(), studio.error().toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("AureonBenchmark");
    return runTests([&] {
        QTemporaryDir temp;
        check(temp.isValid() && app.arguments().size() == 2, "Pass the generated sample movie.");
        Studio studio({app.arguments().at(1), temp.path() + "/Movies", temp.path() + "/Cache",
                       temp.path() + "/local.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Launch benchmark workspace");
        run({window, {}}, studio);
    });
}

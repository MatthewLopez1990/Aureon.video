#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <QWheelEvent>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
struct Tracks {
    Studio& editor;
    Screen ui;
    double height(const char* clip) { return ui.get(clip)->height(); }
    void drag(QPoint from, QPoint by) {
        QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 4; ++step) {
            QTest::mouseMove(ui.window, from + by * step / 4);
            QTest::qWait(15);
        }
        QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, from + by);
        QTest::qWait(60);
    }
    void wheel(QPoint at, int turn, Qt::KeyboardModifiers keys) {
        QWheelEvent event(at, ui.window->mapToGlobal(at), {}, {0, turn}, Qt::NoButton, keys,
                          Qt::NoScrollPhase, false);
        QGuiApplication::sendEvent(ui.window, &event);
        QTest::qWait(60);
    }
    // Where a volume key sits on the sound clip, from the height of its drawing area.
    QPoint keyPoint(double gain) {
        auto* area = ui.get("audioEnvelope");
        QVariant y;
        QMetaObject::invokeMethod(area, "keyY", Q_RETURN_ARG(QVariant, y), Q_ARG(QVariant, gain));
        return area->mapToScene({48 * area->property("unit").toDouble(), y.toDouble()}).toPoint();
    }
};
void exercise(Studio& editor, Screen ui) {
    Tracks tracks{editor, ui};
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Workspace");
    ui.click("trySample");
    waitFor([&] { return editor.ready() && !editor.busy(); }, "Load clip", making);
    editor.volumeKeyFor(editor.selectedId(), 48, 1, false);
    waitFor([&] { return !editor.busy() && editor.selectedPart()["volumeKeys"].toList().size() == 1; },
            "One volume key");
    const auto revision = editor.revision();
    const double picture = tracks.height("videoClip"), sound = tracks.height("audioClip");
    ui.capture("tracks-fit");

    // Drag the bottom edge of a track to stretch that track only.
    tracks.drag(ui.point("resizeV0"), {0, 40});
    check(qAbs(tracks.height("videoClip") - picture - 40) <= 1 && tracks.height("audioClip") == sound,
          "One track grows as far as it is dragged");
    // The last track is at the edge of the screen. Holding the pointer there keeps stretching it.
    auto* lanes = ui.get("lanes");
    const auto toEnd = [&] {
        lanes->setProperty("contentY", lanes->property("contentHeight").toDouble() - lanes->height());
        QTest::qWait(60);
    };
    toEnd();
    const auto edge = ui.point("resizeA0");
    QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, edge);
    QTest::mouseMove(w, {edge.x(), 896});
    waitFor([&] { return tracks.height("audioClip") > sound + 90; }, "Stretch past the edge of the screen", 3000);
    QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, {edge.x(), 896});
    check(lanes->property("contentHeight").toDouble() > lanes->height(), "Taller tracks scroll");
    toEnd();
    auto* header = ui.get("resizeA0");
    auto* clip = ui.get("audioClip");
    check(qAbs(header->mapToScene({0, header->height() / 2}).y() - clip->mapToScene({0, clip->height()}).y()) < 6,
          "The header stays beside its track");
    ui.capture("tracks-tall");

    // A key moves in finer steps on a taller track.
    const auto from = tracks.keyPoint(1);
    tracks.drag(from, {0, -30});
    waitFor([&] { return !editor.busy() && editor.revision() > revision; }, "Move the key");
    const double gain = editor.selectedPart()["volumeKeys"].toList().first().toMap()["gain"].toDouble();
    check(gain > 1 && qAbs(tracks.keyPoint(gain).y() - from.y() + 30) <= 2, "The key lands under the pointer");

    // Option and the wheel stretch the track under the pointer.
    const double before = tracks.height("audioClip"), other = tracks.height("videoClip");
    tracks.wheel(ui.point("audioClip"), 120, Qt::AltModifier);
    check(tracks.height("audioClip") > before && tracks.height("videoClip") == other, "Wheel stretches one track");
    for (int i = 0; i < 40; ++i)
        QMetaObject::invokeMethod(ui.get("timelinePanel"), "stretchTracks", Q_ARG(QVariant, .8));
    check(tracks.height("audioClip") >= 25 && tracks.height("videoClip") >= 25, "Tracks stay usable");

    // Double-click an edge to switch between tall and normal.
    QTest::mouseDClick(w, Qt::LeftButton, Qt::NoModifier, ui.point("resizeA0"));
    QTest::qWait(60);
    check(tracks.height("audioClip") >= 150, "A double-click makes room for keyframes");
    ui.click("trackHeights");
    ui.capture("tracks-menu");
    ui.click("resetTracks");
    waitFor([&] { return tracks.height("audioClip") == sound && tracks.height("videoClip") == picture; },
            "Back to tracks that fill the panel");
    QTest::keyClick(w, Qt::Key_Equal, Qt::AltModifier);
    waitFor([&] { return tracks.height("audioClip") > sound && tracks.height("videoClip") > picture; },
            "A shortcut stretches every track");

    // The zoomed-out overview uses the same places.
    auto* panel = ui.get("timelinePanel");
    QVariant row;
    const auto* bar = ui.get("audioClip");
    QMetaObject::invokeMethod(panel, "laneAt", Q_RETURN_ARG(QVariant, row), Q_ARG(QVariant, true),
                              Q_ARG(QVariant, bar->y() + bar->height() / 2));
    check(row.toInt() == 0, "A drag lands on the track under the pointer");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("TrackWindow");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/prefs.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        exercise(studio, {window, args.at(2)});
    });
}

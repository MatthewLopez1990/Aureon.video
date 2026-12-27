#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using creative::Shape;
using creative::shapedClip;
using creative::validateShape;
namespace {
void wait(Studio& app) {
    check(QTest::qWaitFor([&] { return !app.busy(); }, 60000), "Wait for project action");
    check(app.error().isEmpty(), app.error().toStdString());
}
// The numbers of one take, as a clip of a cut.
void clips() {
    const Source take{"take", Rate(24), 120, true};
    const auto whole = shapedClip("a", take, {}, Rate(24));
    check(whole == clipFrom("a", take, {0, 120}), "An untouched take is an ordinary clip");
    Shape shape;
    shape.part = {24, 96};
    shape.speed = 200;
    shape.scale = 1.5;
    shape.x = .6;
    shape.warmth = .3;
    shape.gain = .5;
    const auto clip = shapedClip("a", take, shape, Rate(24), 10);
    check(clip.picture->range == Span{12, 48} && clip.picture->at == 10 && clip.sound->range == clip.picture->range,
          "Twice the speed takes half the time");
    check(clip.frameAt(12, Rate(24)) == 24 && clip.frameAt(47, Rate(24)) == 94, "Start and end on the chosen frames");
    check(clip.look.warmth == .3 && clip.look.motion == std::vector{Motion{0, .6, .5, 1.5}} && clip.mix.gain == .5,
          "Color, framing and volume come along");
    for (int speed : {25, 60, 75, 100, 130, 150, 333, 400})
        for (int first : {0, 1, 7, 50, 119}) {
            Shape part;
            part.speed = speed;
            part.part = {first, 120};
            const auto cut = shapedClip("a", take, part, Rate(24));
            const int shown = cut.frameAt(cut.picture->range.first, Rate(24));
            check(std::abs(shown - first) <= std::max(1, speed / 100) && cut.picture->range.end <= cut.available(Rate(24)),
                  "Every speed starts where the filmmaker put it");
        }
    Shape broken;
    broken.part = {30, 130};
    rejects([&] { shapedClip("a", take, broken, Rate(24)); }, "frame");
    broken = {};
    broken.speed = 10;
    rejects([&] { validateShape(broken, take); }, "speed");
    broken = {};
    broken.scale = .5;
    rejects([&] { validateShape(broken, take); }, "zoom");
    broken = {};
    broken.gain = 9;
    rejects([&] { validateShape(broken, take); }, "volume");
    check(creative::parseShape(creative::encodeShape(shape)) == shape && creative::parseShape({}) == Shape{},
          "A shape survives saving, and older projects have none");
}
void board(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    auto& film = *app.film();
    app.createProject("Shape", app.home());
    wait(app);
    film.storeShot({}, "Opening", "The balloon rises.", 2);
    wait(app);
    const auto shot = film.shots().first().toMap()["id"].toString();
    film.importTake(shot, QUrl::fromLocalFile(sample));
    wait(app);
    const auto id = film.takes().first().toMap()["id"].toString();
    const int frames = film.takes().first().toMap()["frames"].toInt();
    film.openShape(id);
    wait(app);
    auto now = film.shaping();
    check(now["id"] == id && now["frames"] == frames && now["plain"].toBool() && film.shapePlayer() &&
              now["tiles"].toInt() > 1 &&
              !film.shapeTile(1).isNull(),
          "A take opens on the shot board before it is kept");
    check(QTest::qWaitFor([&] { return !film.shapePlayer()->picture().isNull(); }, 20000), "Show its picture");
    const auto plain = film.shapePlayer()->picture();

    // Dragging shows the change. Letting go saves it.
    auto values = now["shape"].toMap();
    values["exposure"] = -2;
    film.setShape(values, false);
    check(!app.busy() && !film.takes().first().toMap()["shaped"].toBool(), "Dragging writes nothing");
    check(QTest::qWaitFor([&] {
              return film.shapePlayer()->picture().pixelColor(600, 100).lightness() <
                     plain.pixelColor(600, 100).lightness() - 20;
          }, 20000), "The picture darkens at once");
    values["first"] = 24;
    values["end"] = 72;
    values["speed"] = 50;
    values["scale"] = 2;
    values["gain"] = .5;
    film.setShape(values);
    // A second change while the first is being written waits its turn.
    values["contrast"] = 1.2;
    film.setShape(values);
    wait(app);
    wait(app);
    now = film.shaping();
    check(now["length"] == 96 && now["shape"].toMap()["contrast"] == 1.2 && !now["plain"].toBool(),
          "Half speed doubles the length");
    check(film.takes().first().toMap()["shaped"].toBool() && film.takes().first().toMap()["frames"] == frames &&
              app.clipCount() == 0,
          "The take is shaped, its file and the timeline are not touched");
    values["speed"] = 5;
    film.setShape(values);
    check(app.error().contains("speed") && film.shaping()["length"] == 96, "Refuse what cannot play");
    app.clearError();
    film.closeShape();
    check(film.shaping().isEmpty() && !film.shapePlayer(), "Leave the take");

    // The edit gets what was shaped.
    film.sendToEdit(id, shot);
    wait(app);
    wait(app);
    const auto part = app.selectedPart();
    check(app.clipCount() == 1 && app.duration() == 96 && app.selectedPart()["speed"] == 50 &&
              part["exposure"] == -2 && part["contrast"] == 1.2,
          "Insert keeps the trim, speed and color");
    film.planAssembly();
    const auto beat = film.assembly()["shots"].toList().first().toMap();
    check(beat["frames"] == 96 && !beat["short"].toBool(), "The starter cut runs the shot as it was trimmed");
    film.createAssembly(false);
    wait(app);
    check(app.clipCount() == 1 && app.duration() == 96 && app.selectedPart()["speed"] == 50 &&
              app.selectedPart()["exposure"] == -2,
          "The starter cut keeps the trim, speed and color");

    // Color alone leaves the planned length to the shot.
    film.openShape(id);
    wait(app);
    values = creative::encodeShape({}).toVariantMap();
    values["warmth"] = .4;
    film.setShape(values);
    wait(app);
    film.closeShape();
    film.planAssembly();
    check(film.assembly()["shots"].toList().first().toMap()["seconds"] == "2", "The planned length still counts");
    film.discardAssembly();

    const auto folder = app.folder();
    app.closeProject();
    check(QTest::qWaitFor([&] { return !app.editing(); }, 20000), "Close");
    app.openProject(folder);
    wait(app);
    check(film.takeShape(id).warmth == .4 && !film.takeShape(id).timed(), "The shape is saved with the project");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([&] {
        clips();
        board(app.arguments().at(1));
    });
}

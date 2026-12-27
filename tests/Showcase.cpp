// Materialize demonstration projects through the same controller as the editing window.
#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>

using namespace aureon;
using namespace aureon::desktop;
namespace {
void settle(Studio& app) {
    check(QTest::qWaitFor([&] { return !app.busy() && !app.exporting() && !app.film()->working(); },
                          120000),
          "Complete the approved offline action");
    check(app.error().isEmpty(), app.error().toStdString());
    check(!app.film()->online(), "Example never opens a connection");
}
void cue(Studio& app, const QString& type, int at, int duration, double gain, int fadeIn, int fadeOut) {
    auto& film = *app.film();
    film.planSound(type, type, duration, "local.sound", at + 23);
    check(film.review()["route"] == "local.sound" && !film.review()["remote"].toBool(),
          "Local sound only");
    film.approveReview();
    settle(app);
    auto id = film.takes().first().toMap()["id"].toString();
    film.keep(id, {});
    settle(app);
    app.player()->seek(at);
    film.insert(id, "sound");
    settle(app);
    app.setSound(gain, 0, fadeIn, fadeOut);
    settle(app);
    check(app.selectedPart()["soundAt"].toInt() == at, "Place the sound at the chosen instant");
}
void winter(Studio& app, bool apple) {
    auto& film = *app.film();
    app.createProject("First Snow", app.home());
    settle(app);
    const QString idea = "An orange fox steps into the first snow in a pine forest at sunrise. A snowy "
                         "branch shakes loose a flurry of flakes onto its nose. The fox disappears into "
                         "the pines, leaving a trail of paw prints.";
    film.storeScript(idea);
    settle(app);
    film.skipAssets();
    film.assist("shots", idea, apple ? "apple" : "quick", "");
    settle(app);
    auto shots = film.suggestion()["shots"].toList();
    check(shots.size() == 3, "Three sample shots");
    QTextStream log(stdout);
    log << "First Snow · " << (apple ? "Apple on-device shot planning" : "Quick plan") << Qt::endl;
    for (auto item : shots)
        log << item.toMap()["name"].toString() << " — " << item.toMap()["action"].toString() << Qt::endl;
    film.acceptSuggestion({});
    settle(app);
    // Preserve the proposed plan as v1 and revise the camera directions to fit the illustrated takes.
    const int durations[]{4, 5, 3};
    const QString names[]{"Across the clearing", "First snowfall", "Paw prints"};
    const QString directions[]{
        "Open wide on the orange fox crossing the snow at sunrise. Follow its steps past the pines.",
        "Move close as the fox stops and lifts its nose. Loose snow falls from a trembling branch.",
        "Let the fox slip behind the trees. Hold on the trail of prints in the snow."};
    for (int i = 0; i < 3; ++i) {
        const auto item = film.shots().at(i).toMap();
        film.storeShot(item["id"].toString(), names[i], directions[i], durations[i]);
        settle(app);
        check(film.shotHistory(item["id"].toString()).size() == 2, "Retain the previous planning notes");
    }
    film.planAssembly();
    check(film.assembly()["winter"].toBool(), "Offer the matching illustrated sequence");
    film.createAssembly(true);
    settle(app);
    check(app.duration() == 288 && app.sequenceList().size() == 2, "Keep the original cut");
    for (int frame : {96, 216}) {
        app.markAt(frame);
        settle(app);
    }
    cue(app, "Wind", 0, 12, .56, 20, 25);
    cue(app, "Footsteps", 0, 4, .32, 4, 8);
    cue(app, "Chimes", 216, 3, .24, 2, 20);
    check(app.clipCount() == 6 && app.tracks().size() == 4,
          "Three independently adjustable audio lanes");
}
void materialize(const QStringList& args) {
    QTemporaryDir temp;
    check(temp.isValid() && args.size() == 4,
          "Pass the source fixture, output directory and rain, winter or apple");
    const QString action = args[3];
    check(action == "rain" || action == "winter" || action == "apple", "Supported example");
    auto root = QFileInfo(args[2]).absoluteFilePath();
    const auto name = action == "rain" ? "Before the Rain" : "First Snow";
    const auto destination = root + "/" + name + ".mp4";
    check(QDir().mkpath(root) && !QFileInfo::exists(destination) &&
              !QFileInfo::exists(root + "/" + name + ".aureon"),
          "Choose an unused output location");
    Studio app({args[1], root, temp.filePath("cache"), temp.filePath("local.ini")});
    if (action == "rain") {
        app.example();
        settle(app);
    } else
        winter(app, action == "apple");
    auto location = app.folder();
    auto revision = app.revision();
    check(!QFileInfo(location.toLocalFile()).isHidden(), "The finished project is visible");
    app.save();
    settle(app);
    app.closeProject();
    settle(app);
    app.openProject(location);
    settle(app);
    check(app.ready() && app.duration() == 288 && app.revision() == revision && app.hasAudio() &&
              app.film()->shots().size() == 3,
          "Reopen an editable complete example");
    app.exportMovie(QUrl::fromLocalFile(destination));
    settle(app);
    const auto receipt = app.lastExport();
    check(receipt["frames"].toInt() == 288 && receipt["samples"].toLongLong() == 576000 &&
              receipt["revision"].toLongLong() == revision,
          "12-second pinned export");
    QTextStream(stdout) << name << "   revision " << revision
                        << "   288 frames   576000 samples per channel   " << destination << Qt::endl;
    app.closeProject();
    settle(app);
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    return runTests([&] { materialize(app.arguments()); });
}

#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "creative/Portable.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon;
using namespace aureon::desktop;
namespace {
void wait(Studio& app, bool error = false) {
    check(QTest::qWaitFor([&] { return !app.busy(); }, 20000), "Wait for project action");
    check(error != app.error().isEmpty(), app.error().toStdString());
}
void exercise(const QString& sample) {
    QTemporaryDir scratch;
    const auto path = scratch.filePath("Alternate angle.mov");
    check(QFile::copy(sample, path), "Stage footage");
    Studio app({sample, scratch.filePath("movies"), scratch.filePath("cache"),
                scratch.filePath("settings.ini")});
    auto& film = *app.film();
    app.example();
    wait(app);
    auto original = app.selectedPart()["source"].toString();
    check(app.tracks().at(1).toMap()["contents"].toString().contains("Footsteps") &&
              app.tracks().last().toMap()["contents"].toString().contains("Wind"),
          "The example names both audio channels for their content");
    auto first = film.shots().first().toMap()["id"].toString();
    auto revision = app.revision();
    auto files = app.library().size();
    auto jobs = film.jobs().size();
    QSignalSpy ready(&film, &Film::takeReady);
    film.importTake(first, QUrl::fromLocalFile(path));
    wait(app);
    check(ready.count() == 1 && film.takes().size() == 4 && film.jobs().size() == jobs &&
              app.library().size() == files && app.revision() == revision,
          "Import a take without a generation or timeline edit");
    auto candidate = film.takes().first().toMap();
    auto id = candidate["id"].toString();
    check(candidate["imported"].toBool() && !candidate["sample"].toBool() && !candidate["kept"].toBool(),
          "Identify imported media and separate Keep");
    check(QFile::remove(path), "Remove the original after importing");

    QSignalSpy copied(&app, &Studio::copyReady);
    app.collectAt(QUrl::fromLocalFile(scratch.path()));
    wait(app);
    check(copied.count() == 1, "Collected with unkept take");
    auto copy = copied.first().first().toUrl().toLocalFile();
    check(!QFileInfo(copy).isHidden(), "User can see the portable copy");
    auto portable = Project::open(copy);
    auto saved = creative::Book::open(*portable).take(id);
    check(media::hashFile(creative::takePath(copy, saved.digest, saved.suffix), {}) ==
              saved.digest.toStdString(),
          "Unkept take travels with the project");
    film.previewReplacement(id, 0, false);
    wait(app, true);
    app.clearError();
    film.keep(id, first);
    wait(app);
    check(app.revision() == revision && app.library().size() == files + 1, "Keep in bin");
    film.previewReplacement(id, 4, false);
    check(!film.change().isEmpty() && film.change().value("changes").toList().size() == 1,
          "Review one affected shot");
    film.tryChange(true);
    wait(app);
    check(film.comparing() && app.selectedPart()["source"].toString() == original &&
              app.revision() == revision,
          "Compare without changing");
    film.stopComparison();
    film.applyChange(false);
    wait(app);
    check(app.duration() == 288 && app.selectedPart()["source"].toString() == id && app.first() == 4 &&
              app.end() == 100 && app.revision() == revision + 1,
          "Replace picture only and preserve the cut timing");
    app.undo();
    wait(app);
    check(app.duration() == 288 && app.selectedPart()["source"].toString() == original,
          "Undo replacement");
    film.previewReplacement(id, 150, false);
    wait(app, true);
    app.clearError();
    film.previewReplacement(id, 150, true);
    check(film.change()["changes"].toList().size() >= 3, "Closing a gap lists moved clips");
    film.applyChange(true);
    wait(app);
    check(app.sequenceList().size() == 2 && app.selectedPart()["source"].toString() == id,
          "User requested an alternate cut");
    app.switchCut(app.sequenceList().first().toMap()["id"].toString());
    wait(app);
    check(app.duration() == 288 && app.selectedPart()["source"].toString() == original,
          "Original untouched by alternate");
    film.importTake(first, QUrl::fromLocalFile(QFileInfo(sample).absolutePath() + "/Rain/Impact.wav"));
    wait(app, true);
    check(film.takes().size() == 4, "Audio cannot be mistaken for a shot");
    app.clearError();
    app.reviewImport(QUrl::fromLocalFile(QFileInfo(sample).absolutePath() + "/Rain/Impact.wav"), false,
                     128);
    wait(app);
    check(app.importSummary().contains("00:00:05:08"), "Review the precise placement of imported sound");
    app.acceptImport(true);
    wait(app);
    check(app.selectedPart()["soundAt"].toInt() == 128 && app.selectedPart()["audioLane"].toInt() == 2,
          "Place an imported sound on an independent track at the requested frame");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1)); });
}

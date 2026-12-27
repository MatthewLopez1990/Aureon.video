#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
void settle(Studio& studio) {
    check(QTest::qWaitFor([&] { return !studio.busy() && !studio.film()->working(); }, 75000),
          "Batch finished");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
void reservations(const QString& dir) {
    auto project = Project::create(dir + "/batch.aureon", "Batch");
    Jobs jobs;
    Request frame;
    frame.route = "fal.flux";
    frame.prompt = "A traveler wearing blue.";
    frame.account = "Private";
    frame.binding = QString(64, 'a');
    frame.asset = creative::fresh();
    frame.view = "Front";
    auto side = frame;
    side.view = "Profile";
    rejects([&] { jobs.approveBatch({frame, side}, quote(frame)); }, "limit");
    check(jobs.entries.isEmpty(), "No partial reservation when a set exceeds the limit");
    const auto ids = jobs.approveBatch({frame, side}, 2 * quote(frame));
    check(ids.size() == 2 && jobs.exposure().reserved == 2 * quote(frame),
          "Reserve the full set before submission");
    jobs.begin(ids.first());
    jobs.store(*project);
    auto reopened = Jobs::open(*project);
    check(reopened.at(ids.first()).phase == Phase::Uncertain &&
              reopened.at(ids.last()).phase == Phase::Cancelled &&
              reopened.exposure().reserved == quote(frame),
          "After interruption, never submit queued work or repeat an uncertain charge");
}
void guided(const QString& sample) {
    QTemporaryDir dir;
    reservations(dir.path());
    Studio studio(
        {sample, dir.filePath("projects"), dir.filePath("cache"), dir.filePath("session.ini")});
    auto& film = *studio.film();
    studio.createProject("River", studio.home());
    settle(studio);
    const auto project = studio.folder();
    const QString story = "River arrives on the coast. Wind sweeps the beach. The sun sets.";
    film.storeScript(story);
    settle(studio);
    film.assist("shots", story, "quick", "");
    check(studio.error().contains("Assets") && film.suggestion().isEmpty() && !studio.busy(),
          "A backend gate also covers story requests outside the guide");
    studio.clearError();
    film.setTargetSeconds(9);
    check(film.forecast()["seconds"] == 9 && film.forecast()["count"] == 3,
          "A short story has three playable beats");
    QStringList states;
    QObject::connect(&film, &Film::jobsChanged, &film, [&] {
        if (film.working()) {
            for (const auto& row : film.jobs())
                if (row.toMap()["active"].toBool())
                    states << row.toMap()["name"].toString();
        }
    });
    film.createReference("Character", "River", "Blue scarf. Front, side and back.", "local.study");
    settle(studio);
    const auto asset = film.assets().first().toMap()["id"].toString();
    check(film.jobs().size() == 3 && film.assets().first().toMap()["approved"] == 3 &&
              film.shots().isEmpty() && film.review().isEmpty() && film.canPlanShots(),
          "One request creates every angle and no premature shots or second confirmation");
    check(states.contains("River • Front") && states.contains("River • Back") &&
              film.batch()["ready"] == 3,
          "Progress identifies the active angle and finished count");
    const auto view = film.views(asset).at(1).toMap()["id"].toString();
    film.removeView(view);
    settle(studio);
    check(film.views(asset).at(1).toMap()["id"].toString().isEmpty() &&
              film.resolve("@River")["refs"].toList().size() == 2,
          "Remove a single unwanted picture");
    film.generateViews(asset, "local.study", "*");
    settle(studio);
    check(film.jobs().size() == 5 && !film.views(asset).at(1).toMap()["number"].toInt(),
          "Remaking a set respects explicitly omitted angles");
    film.assist("shots", story, "quick", "");
    settle(studio);
    check(film.suggestion()["shots"].toList().size() == 3 &&
              film.suggestion()["shots"].toList().first().toMap()["action"].toString().contains(
                  "@River.front"),
          "The story can now use one clean frame");
    film.generateSuggestion("local.story");
    settle(studio);
    check(film.shots().size() == 3 && film.takes().size() == 3 && film.jobs().size() == 8 &&
              film.suggestion().isEmpty() && film.review().isEmpty(),
          "All three videos from one request");
    for (const auto& shot : film.shots())
        check(!shot.toMap()["choice"].toString().isEmpty(), "New takes are ready to assemble");
    film.planAssembly();
    check(film.assembly()["previews"] == 0, "The cut will use the generated videos");
    film.createAssembly();
    settle(studio);
    check(studio.clipCount() == 3 && studio.duration() == 9 * 24,
          "Timeline follows the requested length");
    const auto take = film.takes().first().toMap()["id"].toString();
    film.removeTake(take);
    settle(studio);
    check(film.takes().size() == 2 && studio.clipCount() == 3,
          "Remove from takes without damaging an edit");
    studio.closeProject();
    settle(studio);
    studio.openProject(project);
    settle(studio);
    check(film.targetSeconds() == 9 && film.takes().size() == 2 && film.jobs().size() == 8 &&
              !film.views(asset).at(1).toMap()["number"].toInt() && studio.clipCount() == 3,
          "Reopen preserves the goal and hidden media without resubmission");
    film.createShotVideo({}, "Twilight", "The sun sets.", 4, "local.story");
    settle(studio);
    check(film.shots().size() == 4 && film.takes().size() == 3 &&
              !film.shots().last().toMap()["choice"].toString().isEmpty() && studio.clipCount() == 3,
          "Save and make one new shot without changing an existing timeline");
    film.createShotVideo({}, "Invalid", "Unusable length.", 99, "local.story");
    check(!studio.error().isEmpty() && film.shots().size() == 4 && film.jobs().size() == 9,
          "An invalid shot cannot buy work or leave a partial card");
    studio.clearError();

    // Aspect ratio persistence, custom scene/shot/duration planning, inline shot duration, referenceRoute
    check(film.aspectRatio() == "16:9" && film.referenceRoute()["id"] == "local.story",
          "Default aspect ratio is widescreen 16:9 with local storyboard reference route");
    film.setAspectRatio("9:16");
    settle(studio);
    check(film.aspectRatio() == "9:16", "Aspect ratio updates on project");
    const auto firstShotId = film.shots().first().toMap()["id"].toString();
    film.setShotSeconds(firstShotId, 7);
    settle(studio);
    check(film.shots().first().toMap()["seconds"] == 7, "Inline shot seconds update cleanly");
    film.planShots("Act 1\nRiver enters.\n\nAct 2\nStorm gathers.", "quick", "", 2, 4, 6);
    settle(studio);
    check(film.suggestion()["shots"].toList().size() == 4 && film.suggestion()["seconds"] == 24 &&
              film.suggestion()["shots"].toList().first().toMap()["scene"] == "Act 1" &&
              film.suggestion()["shots"].toList().last().toMap()["scene"] == "Act 2",
          "Custom planShots creates requested scenes, shot count, and clip duration");
    film.acceptSuggestion("");
    settle(studio);
    studio.closeProject();
    settle(studio);
    studio.openProject(project);
    settle(studio);
    check(film.aspectRatio() == "9:16" && film.shots().size() == 8 &&
              film.shots().first().toMap()["seconds"] == 7 &&
              film.shots().last().toMap()["scene"] == "Act 2",
          "Aspect ratio, inline shot duration, and scene labels persist across reopen");

    // End-to-end multi-character reference resolution + 9:16 vs 16:9 storyboard take dimensions
    film.createReference("Character", "Alice", "Red wool coat, short dark hair.", "local.study");
    settle(studio);
    film.createReference("Character", "Bob", "Yellow raincoat, glasses.", "local.study");
    settle(studio);
    film.createReference("Set", "Harbor Pier", "Weathered wood, foggy dawn.", "local.study");
    settle(studio);
    const QString castShot = "@Alice.front hands a lantern to @Bob.front on @HarborPier.wide.";
    const auto resolvedRef = film.resolve(castShot, "fal.wan-reference");
    const auto direction = resolvedRef["direction"].toString();
    const auto refs = resolvedRef["refs"].toList();
    check(refs.size() == 3 && refs[0].toMap()["alias"] == "Alice" && refs[0].toMap()["index"] == 1 &&
              refs[1].toMap()["alias"] == "Bob" && refs[1].toMap()["index"] == 2 &&
              refs[2].toMap()["alias"] == "HarborPier" && refs[2].toMap()["index"] == 3 &&
              direction.contains("Alice (Image 1)") && direction.contains("Bob (Image 2)") &&
              direction.contains("Harbor Pier (Image 3)") &&
              direction.contains("ignore reference backdrop"),
          "Multi-character resolution binds exact Image slots without swapping A and B");
    const auto resolvedStart = film.resolve(castShot, "fal.animate");
    check(resolvedStart["referenceMode"] == "start", "Start-frame route reports start mode");

    film.createShotVideo({}, "Vertical Cast", castShot, 2, "local.story", "Scene 3 · Pier");
    settle(studio);
    const auto vertTake = film.shots().last().toMap()["choice"].toString();
    film.keep(vertTake, film.shots().last().toMap()["id"].toString());
    settle(studio);
    {
        auto onDisk = Project::open(project.toLocalFile());
        const auto media = onDisk->read().library.at(vertTake.toStdString());
        check(media.width == 720 && media.height == 1280,
              "9:16 project generates 720x1280 local storyboard take");
    }
    film.setAspectRatio("16:9");
    settle(studio);
    film.createShotVideo({}, "Wide Cast", castShot, 2, "local.story", "Scene 3 · Pier");
    settle(studio);
    const auto wideTake = film.shots().last().toMap()["choice"].toString();
    film.keep(wideTake, film.shots().last().toMap()["id"].toString());
    settle(studio);
    {
        auto onDisk = Project::open(project.toLocalFile());
        const auto media = onDisk->read().library.at(wideTake.toStdString());
        check(media.width == 1280 && media.height == 720,
              "16:9 project generates 1280x720 local storyboard take");
    }
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    return runTests([&] { guided(app.arguments().at(1)); });
}

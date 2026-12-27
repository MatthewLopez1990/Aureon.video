#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon::desktop;
namespace {
void wait(Studio& studio) {
    check(QTest::qWaitFor([&] { return !studio.busy(); }, 90000),
          "Writing or editing operation completed");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
void exercise(const QString& fixture) {
    QTemporaryDir temp;
    Studio studio(
        {fixture, temp.path() + "/Movies", temp.path() + "/cache", temp.path() + "/local.ini"});
    auto& film = *studio.film();
    studio.createProject("Snow", studio.home());
    wait(studio);
    const QString full = "Beginning\nMara boards the train.\n\nTurning point\nA violin case "
                         "falls.\n\nResolution\nShe catches it.";
    film.storeScript(full);
    wait(studio);
    const auto sections = film.storySections();
    check(sections.size() == 4 && sections.first().toMap()["text"] == full &&
              sections[2].toMap()["text"] == "A violin case falls.",
          "The full story and three distinct sections are available to the shot planner");
    film.skipAssets();
    const auto originalHistory = film.scripts();
    film.assist("shots", sections[2].toMap()["text"].toString(), "quick", "", 5);
    wait(studio);
    check(film.suggestion()["source"] == "A violin case falls." && film.suggestion()["seconds"] == 5 &&
              film.targetSeconds() == 15,
          "An independent section plan leaves the film target alone");
    film.acceptSuggestion("");
    wait(studio);
    check(film.scripts() == originalHistory && !film.shots().isEmpty(),
          "Adding a passage to Shots cannot replace the story, even in history");
    const auto excerptId = film.shots().first().toMap()["id"].toString();
    for (const auto& item : film.shots()) {
        const auto shot = item.toMap();
        check(shot["prompt"].toString().contains("violin case") &&
                  !shot["prompt"].toString().contains("Mara"),
              "Only the selected passage becomes a shot");
        film.archive(shot["id"].toString());
        wait(studio);
    }
    check(!excerptId.isEmpty() && film.shots().isEmpty(), "Archive passage shots");
    film.assist("shots", sections[3].toMap()["text"].toString(), "quick", "", 5);
    wait(studio);
    film.addAsset("Character", "Mara", "Raincoat");
    wait(studio);
    film.generateSuggestion("local.story");
    check(QTest::qWaitFor([&] { return !studio.busy() && !film.working(); }, 40000),
          "Generate an excerpt");
    check(studio.error().isEmpty() && film.scripts() == originalHistory && film.shots().size() == 1 &&
              film.takes().size() == 1,
          "Generating a short passage after unrelated edits keeps the story");
    auto copy = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(copy);
    wait(studio);
    check(film.scripts() == originalHistory && film.shots().size() == 1 &&
              film.shots().first().toMap()["seconds"] == 5,
          "Reopen the original story separately from one planned passage");
    film.storeScript("## Departure\nShe leaves. Boats wait.\n## Return\nShe arrives.");
    wait(studio);
    const auto headings = film.storySections();
    check(headings.size() == 3 && headings[1].toMap()["label"].toString().contains("Departure") &&
              headings[1].toMap()["text"] == "She leaves. Boats wait." &&
              headings[2].toMap()["text"] == "She arrives.",
          "Named outline sections do not require blank lines");
    film.storeScript("Wind over the bay.\nShe mends the sail.\nA distant horn.");
    wait(studio);
    check(film.storySections().size() == 4 &&
              film.storySections()[1].toMap()["text"] == "Wind over the bay.",
          "Plain lines remain separate selectable passages");
    film.storeScript("INT. CABIN - MORNING\nA clock ticks.\n\nEXT. DECK - NIGHT\nRain begins.");
    wait(studio);
    check(film.storySections().size() == 3 &&
              film.storySections()[1].toMap()["text"].toString().contains("CABIN") &&
              film.storySections()[2].toMap()["text"].toString().contains("Rain begins."),
          "Preserve scene location and time instead of mistaking them for headings");
    film.storeScript("A plane takes off. Its wheels fold away. The ground recedes.");
    wait(studio);
    check(film.storySections().size() == 4 &&
              film.storySections()[3].toMap()["text"] == "The ground recedes.",
          "A single paragraph can be planned sentence by sentence");
    studio.closeProject();
    wait(studio);
    studio.createProject("Snow second draft", studio.home());
    wait(studio);
    const auto idea =
        QString("A fox leaves its den. Snow falls through the pines. Its tracks disappear.");
    film.storeScript(idea);
    wait(studio);
    film.setTargetSeconds(12);
    film.skipAssets();
    film.assist("shots", idea, "quick", "");
    wait(studio);
    check(film.suggestion()["shots"].toList().size() == 3 && film.shots().isEmpty(),
          "Draft beside original, no purchase");
    film.discardSuggestion();
    check(film.shots().isEmpty() && film.script() == idea, "Discard preserves input");
    film.assist("shots", idea, "quick", "");
    wait(studio);
    film.acceptSuggestion("");
    wait(studio);
    check(film.shots().size() == 3 && !studio.occupied() && film.jobs().empty(),
          "Accepting creates cards only");
    studio.trySample();
    wait(studio);
    studio.player()->seek(96);
    studio.splitAt(96);
    wait(studio);
    auto previous = studio.revision();
    auto original = studio.sequenceId();
    film.previewChange("lead", .5);
    auto review = film.change();
    check(review["summary"].toString().contains("earlier") && !review["after"].toString().isEmpty() &&
              studio.selectedPart()["soundAt"].toInt() == 96,
          "Proposed change only");
    film.tryChange(true);
    wait(studio);
    check(film.comparing() && studio.revision() == previous,
          "Audition a proposed change without committing");
    film.stopComparison();
    film.previewChange("lead", .25);
    film.applyChange(false);
    wait(studio);
    check(studio.revision() == previous + 1 && studio.selectedPart()["soundAt"].toInt() == 90,
          "Adjust and apply exactly once");
    studio.undo();
    wait(studio);
    check(studio.selectedPart()["soundAt"].toInt() == 96, "Undo proposal");
    film.previewChange("lead", .5);
    studio.markAt(96);
    wait(studio);
    const auto marked = studio.revision();
    film.applyChange(false);
    check(studio.error().contains("changed") && studio.revision() == marked, "Stale proposal blocked");
    studio.clearError();
    film.previewChange("shorten", 1);
    film.applyChange(true);
    wait(studio);
    check(studio.sequenceId() != original && studio.duration() == 216, "Review on duplicate");
    studio.switchCut(original);
    wait(studio);
    check(studio.duration() == 240 && studio.revision() == marked, "Main cut still intact");
    film.planAssembly();
    check(film.assembly()["shots"].toList().size() == 3 && studio.clipCount() == 2,
          "Storyboard plan is non-mutating");
    film.createAssembly();
    wait(studio);
    check(studio.sequenceId() != original && studio.clipCount() == 3 && studio.duration() == 288 &&
              film.jobs().isEmpty(),
          "Made a free starter film on a new sequence");
    studio.switchCut(original);
    wait(studio);
    check(studio.duration() == 240 && studio.clipCount() == 2, "Rough cut never replaces the original");
    const auto plain = studio.revision();
    film.assist("edit", "Trim half a second off the end of clip 2 and make everything black and white",
                "quick", "");
    wait(studio);
    const auto asked = film.change();
    check(asked["action"] == "ask" && asked["steps"].toStringList().size() == 2 &&
              asked["summary"] == "2 changes" && studio.revision() == plain,
          "A request in plain words is shown before anything changes");
    film.tryChange(true);
    wait(studio);
    check(film.comparing() && studio.revision() == plain, "Watch the requested version first");
    film.stopComparison();
    film.applyChange(false);
    wait(studio);
    // Revisions are numbered across every cut in the project, so only the order matters here.
    check(studio.duration() == 228 && studio.revision() > plain, "Apply what was reviewed");
    studio.undo();
    wait(studio);
    check(studio.duration() == 240, "One undo takes the whole request back");
    // Extending needs new footage, which is made after the rest is saved. Stopping there must show
    // what was saved, or every later edit is refused.
    film.assist("edit", "Trim half a second off the start of clip 1 and extend clip 2 by 2 seconds",
                "quick", "");
    wait(studio);
    check(film.change()["steps"].toStringList().size() == 2, "Review a trim and an extension");
    const auto beforeStop = studio.revision();
    QSignalSpy notices(&studio, &Studio::notice);
    film.applyChange(false);
    studio.cancel();
    wait(studio);
    check(studio.duration() == 228 && studio.revision() > beforeStop,
          "Stopping an extension shows the changes that were saved");
    check(notices.count() == 1 && notices.first().first().toString().contains("Undo"),
          "Say that part of the request was applied");
    studio.undo();
    wait(studio);
    check(studio.duration() == 240, "The cut can still be edited after stopping");
    film.assist("edit", "Paint the sky green", "quick", "");
    check(QTest::qWaitFor([&] { return !studio.busy(); }, 15000), "Read a request");
    check(studio.error().contains("assistant") && film.change().isEmpty(), "Say what cannot be read");
    studio.clearError();
    film.assist("assets", idea, "quick", "");
    wait(studio);
    film.acceptSuggestion("");
    wait(studio);
    check(film.assets().size() == 3, "Reviewed references become drafts");
    film.assist("shorten", idea, "quick", "");
    wait(studio);
    film.acceptSuggestion("The fox ventures into snow.");
    wait(studio);
    check(film.script() == "The fox ventures into snow." && film.scripts().contains(idea),
          "Both revisions retained");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1)); });
}

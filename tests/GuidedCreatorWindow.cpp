#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

using namespace aureon::desktop;
using namespace ui_test;
namespace {
void exercise(Studio& app, Screen ui) {
    auto& film = *app.film();
    const auto settle = [&] {
        check(QTest::qWaitFor([&] { return !app.busy() && !film.working(); }, 60000), "Batch finished");
        check(app.error().isEmpty(), app.error().toStdString());
        QTest::qWait(80);
    };
    auto* w = ui.window;
    w->resize(1360, 834);
    waitFor([&] { return w->isExposed(); }, "Expose projects");
    ui.click("newProject");
    ui.click("createProject");
    ui.click("skipSetup");
    settle();
    check(w->property("room") == "Story", "Every new project begins with Story");
    check(!ui.find("generateShot") && !ui.find("generateDraft"), "No premature generation");
    check(!ui.get("skipStory")->property("primary").toBool(),
          "The empty story guides writing before skipping");
    auto* story = ui.get("storyText");
    story->setProperty("text", "A fox steps into the first snow. A branch drops white flakes on her "
                               "nose. Her tracks lead home.");
    auto* ratioChoice = ui.get("projectAspectRatio");
    check(film.aspectRatio() == "16:9" && ratioChoice->property("currentValue") == "16:9",
          "New project defaults to widescreen 16:9");
    film.setAspectRatio("9:16");
    settle();
    check(film.aspectRatio() == "9:16" && ratioChoice->property("currentValue") == "9:16",
          "Aspect ratio selector reflects project ratio");
    film.setAspectRatio("16:9");
    settle();
    check(!ui.find("suggestShots") && !ui.find("planFromStory") && !ui.find("addShot"),
          "Story keeps narrative work separate from shot planning");
    ui.get("planBudget");
    ui.capture("story");
    ui.click("findAssets");
    ui.get("generateDraft");
    check(film.shots().isEmpty() && film.suggestion()["images"] == 8 && film.jobs().isEmpty(),
          "Outline to reference list without generating shots");
    ui.capture("asset-list");
    ui.click("generateDraft");
    waitFor([&] { return film.working() && ui.find("batchProgress"); }, "Visible image progress");
    ui.capture("generating-images");
    settle();
    check(w->property("room") == "Assets" && film.jobs().size() == 8 && film.shots().isEmpty(),
          "One request generates all angles for every item");
    ui.capture("assets");
    ui.click("deleteProfile");
    settle();
    check(!ui.find("deleteProfile") && ui.find("deleteFront"), "One image leaves the asset");
    ui.click("newAsset");
    ui.get("assetName")->setProperty("text", "Traveler");
    ui.get("assetNotes")
        ->setProperty("text", "Blue jacket, cropped hair. Front, back, side, long shot and close-up.");
    check(ui.get("createAsset")->property("text").toString().contains("5"),
          "The number of separate pictures is clear before the click");
    ui.capture("new-reference");
    ui.click("createAsset");
    settle();
    check(film.jobs().size() == 13 && film.assets().size() == 4, "Create starts all five views");
    ui.capture("extra-angles");
    ui.click("editAsset");
    ui.get("assetNotes")
        ->setProperty("text", "Blue jacket, cropped hair, gray scarf. Front, back, side and long shot.");
    ui.click("remakeEditedAsset");
    settle();
    check(film.assets().size() == 4 && film.jobs().size() == 18 &&
              film.assets().last().toMap()["notes"].toString().contains("gray scarf"),
          "One edit can regenerate all active views, including an earlier optional view");
    w->resize(900, 610);
    ui.capture("asset-compact");
    check(!ui.find("planShots"), "Assets never converts a script directly");
    ui.click("goToShots");
    check(w->property("room") == "Shots" && film.suggestion().isEmpty() && film.shots().isEmpty(),
          "Opening Shots is navigation only");
    ui.capture("empty-shots");
    ui.click("planFromStory");
    auto* section = ui.get("storySection");
    check(section->property("count").toInt() == 4 && section->property("currentIndex") == 0,
          "The full story and individual beats are available");
    section->setProperty("currentIndex", 2);
    auto* passage = ui.get("storyPassage");
    check(passage->property("text").toString() == "A branch drops white flakes on her nose.",
          "Source selector previews only the second story beat");
    ui.get("planScenes")->setProperty("text", "1");
    ui.get("planShots")->setProperty("text", "1");
    ui.get("planClipSeconds")->setProperty("text", "5");
    ui.capture("selected-passage");
    ui.click("planPassage");
    ui.get("generateDraft");
    check(film.suggestion()["source"] == passage->property("text") &&
              film.suggestion()["seconds"] == 5 && film.suggestion()["shots"].toList().size() == 1 &&
              film.script().contains("tracks"),
          "Planning works on one passage, not on the full story");
    ui.click("editBeat-0");
    ui.get("beatName")->setProperty("text", "Last light");
    ui.get("beatScene")->setProperty("text", "Hillside");
    ui.get("beatDirection")->setProperty("text", "Traveler waits.\nThe wind picks up.");
    ui.click("beatDirection-asset-Traveler");
    check(ui.get("beatDirection")->property("text").toString().contains("@Traveler."),
          "Attach a picture to a draft");
    ui.capture("edit-direction");
    ui.click("beatDirection-asset-Traveler");
    ui.click("saveBeat");
    const auto edited = film.suggestion()["shots"].toList().first().toMap();
    check(edited["name"] == "Last light" && edited["scene"] == "Hillside" &&
              edited["action"] == "Traveler waits.\nThe wind picks up." &&
              edited["refs"].toList().empty(),
          "Keep multiline direction, metadata and explicit removal");
    ui.click("discardSuggestion");
    check(film.shots().isEmpty(), "Discard leaves the board untouched");
    ui.click("planFromStory");
    ui.get("storySection")->setProperty("currentIndex", 0);
    ui.get("planScenes")->setProperty("text", "1");
    ui.get("planShots")->setProperty("text", "3");
    ui.get("planClipSeconds")->setProperty("text", "4");
    ui.click("planPassage");
    ui.get("generateDraft");
    auto* draftSec = ui.get("draftShotSeconds-0");
    draftSec->setProperty("text", "6");
    check(QMetaObject::invokeMethod(draftSec, "editingFinished"), "Edit draft shot duration");
    waitFor([&] { return film.suggestion()["shots"].toList().first().toMap()["seconds"] == 6; },
            "Draft shot duration update persists");
    draftSec = ui.get("draftShotSeconds-0");
    draftSec->setProperty("text", "4");
    check(QMetaObject::invokeMethod(draftSec, "editingFinished"), "Restore 4s draft duration");
    waitFor([&] { return film.suggestion()["shots"].toList().first().toMap()["seconds"] == 4; },
            "Draft shot duration restored");
    ui.capture("video-list-compact");
    check(film.shots().isEmpty(), "Video cost and shots available before one action");
    ui.click("generateDraft");
    waitFor([&] { return film.working() && ui.find("batchProgress"); }, "Visible video progress");
    ui.capture("video-progress");
    settle();
    check(w->property("room") == "Shots" && film.shots().size() == 3 && film.takes().size() == 3,
          "One click creates and fills the board");
    ui.capture("shots-compact");
    w->resize(1360, 834);
    ui.capture("shots");
    ui.click("assemble");
    settle();
    check(!ui.find("approveAssembly"), "A complete board needs no second generation or approval click");
    check(w->property("room") == "Edit" && app.clipCount() == 3 && app.duration() == 288,
          "Three finished takes assembled in Edit");
    ui.capture("edit");
    ui.click("nextSound");
    check(w->property("room") == "Sound", "The guide continues to sound and export");
    ui.click("roomStory");
    w->resize(900, 610);
    ui.capture("story-compact");
    check(ui.point("draftOutline").y() > 110 && ui.point("draftOutline").y() < 350,
          "The primary outline action remains visible at compact height");
    ui.click("skipToEdit");
    check(w->property("room") == "Edit" && app.duration() == 288, "Skipping keeps the cut");
    ui.click("roomShots");
    ui.click("addShot");
    ui.get("shotPrompt")->setProperty("text", "The clouds part over the hillside.");
    ui.capture("manual-shot-compact");
    ui.click("createShotVideo");
    settle();
    check(film.shots().size() == 4 && film.takes().size() == 4 && film.review().isEmpty() &&
              app.duration() == 288,
          "Manually adding a shot can create its video in one step");
    ui.click("editSavedShot");
    ui.get("shotPrompt")->setProperty("text", "A storm clears.\nHold on the ridge.");
    ui.click("shotPrompt-asset-Traveler");
    ui.click("saveShot");
    settle();
    const auto saved = film.shots().last().toMap();
    check(saved["number"].toInt() == 2 && saved["refs"].toList().size() == 1 &&
              saved["prompt"].toString().contains("clears.\nHold") && film.takes().size() == 4,
          "Revise the saved shot without ordering another take");
    ui.click("detachShots");
    waitFor([&] { return ui.find("dock-shots"); }, "Detached shot list");
    ui.click("roomStory");
    const auto later = QString("Mara ties her blue scarf. A kite circles in the wind.");
    ui.get("storyText")->setProperty("text", later);
    ui.click("planFromStory");
    auto* latest = ui.get("storyPassage");
    check(w->property("room") == "Shots" && latest->property("text") == later,
          "A detached list uses the latest saved outline and presents the planner in Shots");
    auto* input = qvariant_cast<QObject*>(latest->property("input"));
    const auto phrase = QString("A kite circles");
    const auto start = int(later.indexOf(phrase));
    check(input && QMetaObject::invokeMethod(input, "select", Q_ARG(int, start),
                                             Q_ARG(int, start + int(phrase.size()))),
          "Highlight a custom passage");
    ui.capture("highlighted-passage");
    ui.click("planPassage");
    ui.get("acceptSuggestion");
    check(film.suggestion()["source"] == phrase && film.script() == later,
          "Only highlighted text reaches the writer, even after a focus change");
    ui.click("discardSuggestion");
    ui.click("dock-shots");
    settle();
    check(film.shots().size() == 4 && film.script() == later,
          "Docking leaves the board and story intact");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("GuidedCreator");
    return runTests([&] {
        QTemporaryDir tmp;
        const auto args = app.arguments();
        check(tmp.isValid() && QDir().mkpath(args.at(2)), "Scratch");
        Studio studio({args[1], tmp.filePath("movies"), tmp.filePath("cache"), tmp.filePath("cfg.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Create window");
        exercise(studio, {window, args.at(2)});
    });
}

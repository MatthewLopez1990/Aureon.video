#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

using namespace aureon::desktop;
using namespace ui_test;
namespace {
const QString mara = "Mara climbs the cliff path at dawn.",
              bell = "She finds the old bell cracked in two.",
              storm = "The storm rolls in and a small boat turns toward the rocks.",
              ending = "She strikes the broken bell and the boat turns away.";

struct Desk {
    Studio& studio;
    Film& film;
    Screen ui;
    QString text(const char* name) { return ui.get(name)->property("text").toString(); }
    void says(const char* name, const QString& words, const char* why) {
        waitFor([&] { return text(name).contains(words); },
                (std::string(why) + " in \"" + text(name).toStdString() + "\"").c_str());
    }
    void settle() {
        waitFor([&] { return !studio.busy(); }, "Story work finished");
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    void write(const QString& story) {
        ui.get("storyText")->setProperty("text", story);
        settle();
        if (film.script() != story)
            ui.click("saveStory");
        settle();
        check(film.script() == story, "Story saved");
    }
    QString selected() {
        auto* input = ui.get("storyText")->property("input").value<QObject*>();
        return input->property("selectedText").toString();
    }
};

void navigates(Desk& desk) {
    auto& ui = desk.ui;
    check(!ui.find("reviewStory") && !ui.find("nextBeat"), "An empty page stays quiet");
    desk.write("One quiet morning.");
    check(!ui.find("nextBeat"), "A single beat has nothing to step through");
    desk.write(QStringList{mara, bell, storm, ending}.join("\n\n"));
    check(ui.get("storyBeat-3") && !ui.find("storyBeat-4"), "One mark for each beat");
    // Saving publishes the beats before the next layout pass has sized the map.
    waitFor(
        [&] {
            auto* first = ui.find("storyBeat-0");
            auto* third = ui.find("storyBeat-2");
            return first && third && first->width() > 0 && third->x() > first->width();
        },
        "The story map has positioned its beats");
    check(qAbs(ui.get("storyBeat-2")->width() - ui.get("storyBeat-0")->width() * 12 / 7) < 0.5,
          "The twelve-word passage takes twelve sevenths of the seven-word passage's width");
    ui.click("storyBeat-2");
    check(desk.selected() == storm, "A mark opens its passage");
    desk.says("storyBeatLabel", "Beat 3 of 4", "Name the current beat");
    ui.click("nextBeat");
    check(desk.selected() == ending && !ui.find("nextBeat"), "Stop at the ending");
    desk.says("storyBeatLabel", "Ending", "Name the last beat");
    desk.says("storyCount", "10 of 37 words selected", "Measure the selected passage");
    ui.click("previousBeat");
    check(desk.selected() == storm, "Step back through the story");
    ui.capture("beats");
}

void rearranges(Desk& desk) {
    auto& ui = desk.ui;
    const auto before = desk.film.script();
    ui.click("storyBeat-1");
    ui.click("beatLater");
    desk.settle();
    const auto moved = QStringList{mara, storm, bell, ending}.join("\n\n");
    check(desk.film.script() == moved && desk.text("storyText") == moved, "Swap two passages exactly");
    check(desk.selected() == bell, "The moved passage stays selected");
    check(desk.film.scripts().contains(before), "The earlier order stays in History");
    ui.click("beatEarlier");
    desk.settle();
    check(desk.film.script() == before, "Moving back restores the text");
    ui.click("storyBeat-0");
    check(!ui.find("beatEarlier") && ui.find("beatLater"), "The first beat cannot move earlier");

    const auto headed =
        "Beginning\n" + mara + "\n\nTurning point\n" + storm + "\n\nResolution\n" + ending;
    desk.write(headed);
    ui.click("storyBeat-1");
    desk.says("storyBeatLabel", "Turning point", "Use the writer's headings");
    ui.click("beatEarlier");
    desk.settle();
    check(desk.film.script() ==
              "Turning point\n" + storm + "\n\nBeginning\n" + mara + "\n\nResolution\n" + ending,
          "A heading travels with its passage");
    // A loose passage below a heading would be read as part of that heading.
    desk.write(mara + "\n\nEnding\n" + ending);
    ui.click("storyBeat-0");
    check(!ui.find("beatLater"), "Never merge a loose passage into the next heading");

    desk.write(QStringList{mara, bell, storm}.join("\n\n"));
    ui.click("storyBeat-1");
    ui.get("storyText")->setProperty("text", desk.film.script() + " And then");
    check(!ui.find("beatLater") && ui.get("storyText")->property("text").toString().endsWith("then"),
          "Unsaved typing is never rearranged");
    desk.write(desk.film.script());
}

void estimates(Desk& desk) {
    auto& ui = desk.ui;
    auto& film = desk.film;
    check(film.targetSeconds() == 15, "Usual planning length");
    ui.click("guideLength-60");
    check(film.targetSeconds() == 60 && desk.text("guideSeconds") == "60", "Choose a planning length");
    desk.says("guideEstimate", "60 s", "Estimate the chosen length");
    auto* field = ui.get("guideSeconds");
    field->setProperty("text", "0");
    QMetaObject::invokeMethod(field, "editingFinished");
    check(film.targetSeconds() == 60 && desk.text("guideSeconds") == "60", "Reject an empty film");
    field->setProperty("text", "5");
    QMetaObject::invokeMethod(field, "editingFinished");
    check(film.targetSeconds() == 5, "Type an exact length");
    desk.write(QStringList{mara, bell, storm, ending}.join("\n\n"));
    desk.says("guideFit", "Tight", "Four actions do not fit five seconds");
    ui.click("matchLength");
    check(film.targetSeconds() == 20, "Four shots of about five seconds");
    desk.says("guideFit", "suits", "The suggested length fits");
    check(!ui.find("matchLength"), "Nothing left to match");
    ui.click("guideLength-120");
    desk.says("guideFit", "Roomy", "Two minutes is long for four actions");
    check(film.jobs().isEmpty() && film.shots().isEmpty() && film.writingReview().isEmpty(),
          "Estimates request nothing");
}

void reviews(Desk& desk) {
    auto& ui = desk.ui;
    auto& film = desk.film;
    desk.write("Mara wakes. Then Mara remembers her father.\n\nWhat changes for the main character?");
    ui.click("reviewStory");
    waitFor([&] { return ui.window->property("room") == "Story" && ui.find("reviewReady"); },
            "Open the review");
    desk.says("finding-structure", "ending", "Ask for a missing middle and ending");
    desk.says("finding-inner", "remembers", "A camera cannot see a thought");
    desk.says("finding-question", "What changes", "Point to an unanswered question");
    desk.says("finding-names", "Mara", "Notice a name with no reference");
    ui.capture("review");
    ui.click("open-inner");
    waitFor([&] { return !ui.find("reviewReady"); }, "Go to the passage");
    check(desk.selected() == "remembers", "Select the exact words");

    film.addAsset("Character", "Mara", "A keeper in a yellow coat");
    desk.settle();
    const QString crowded =
        "The crew runs. The mast falls. The sail tears. A rope snaps. The deck tilts. "
        "The lamp goes out.";
    desk.write(
        QStringList{"The boat leaves.", crowded, "The boat drifts.", "The boat sinks.", "Dark."}.join(
            "\n\n"));
    ui.click("reviewStory");
    desk.says("finding-dense", "6", "Count the actions in a crowded beat");
    desk.says("finding-repeat", "The", "Notice beats that open alike");
    desk.says("finding-ending", "short", "Notice an ending with little to show");
    check(!ui.find("finding-names") && !ui.find("finding-question") && !ui.find("finding-structure"),
          "Resolved notes go away");
    ui.click("reviewBeat-1");
    waitFor([&] { return !ui.find("reviewReady"); }, "Go to a beat");
    check(desk.selected() == crowded, "The pacing chart opens a beat");

    desk.write(QStringList{mara, bell, storm, ending}.join("\n\n"));
    film.setTargetSeconds(20);
    ui.click("reviewStory");
    ui.get("reviewClear");
    ui.capture("review-clear");
    // Asking a writer still goes through the usual suggestion, which changes nothing by itself.
    const auto kept = film.script();
    ui.click("reviewDraft");
    ui.get("acceptSuggestion");
    check(film.script() == kept && desk.text("storyText") == kept, "Drafts wait for approval");
    ui.click("discardSuggestion");
    waitFor([&] { return film.suggestion().isEmpty(); }, "Discard the draft");
    ui.click("reviewStory");
    ui.click("reviewShots");
    waitFor([&] { return ui.window->property("room") == "Shots"; }, "Continue to Shots");
    ui.click("roomStory");
}

void compares(Desk& desk) {
    auto& ui = desk.ui;
    ui.click("storyHistory");
    desk.says("revisionSize-0", "Current", "Mark the current version");
    desk.says("revisionSize-1", "words", "Measure earlier versions");
    ui.capture("history");
    ui.click("sheetClose");
    waitFor([&] { return !ui.find("revisionSize-0"); }, "Close History");
}

void picksWriter(Desk& desk) {
    auto& ui = desk.ui;
    auto& film = desk.film;
    film.setHandoff("gemini", true);
    film.prefer("writer", "quick");
    ui.click("storyConnections");
    ui.click("plan-gemini");
    ui.click("usePlan");
    check(film.defaults()["writer"] == "web.gemini" && !ui.find("usePlan"), "Use a writer in Story");
    ui.click("allPlans");
    check(ui.get("plan-gemini")->property("status") == "In use", "Show the writer Story uses");
    ui.capture("writers");
    ui.click("closeAccounts");
    film.prefer("writer", "quick");
}

void fits(Desk& desk) {
    auto& ui = desk.ui;
    ui.window->resize(900, 610);
    QTest::qWait(120);
    const auto text = ui.get("storyText");
    check(text->height() >= 150, "The page keeps most of a small window");
    for (auto name : {"previousBeat", "beatEarlier", "reviewStory", "draftOutline", "saveStory"}) {
        auto* item = ui.window->findChild<QQuickItem*>(name);
        check(item && item->isVisible(), std::string("Shown when small: ") + name);
        const auto box = item->mapRectToScene(item->boundingRect());
        const auto page = text->mapRectToScene(text->boundingRect());
        check(box.right() <= page.right() + 1 && box.bottom() < ui.window->height(),
              std::string("Inside the panel: ") + name);
    }
    ui.capture("compact");
    ui.click("reviewStory");
    ui.capture("compact-review");
    ui.click("sheetClose");
}

void limits(Desk& desk) {
    auto* page = desk.ui.get("storyText");
    const auto kept = desk.film.script();
    page->setProperty("text", QString("word ").repeated(5700));
    desk.says("storyCount", "1,500 characters left", "Warn before the story is too long to save");
    page->setProperty("text", QString("word ").repeated(6100));
    desk.says("storyCount", "Shorten by 500", "Say how much to cut");
    page->setProperty("text", kept);
    desk.settle();
}

void survives(Desk& desk) {
    const auto path = desk.studio.folder();
    const auto script = desk.film.script();
    desk.film.setTargetSeconds(45);
    desk.studio.closeProject();
    desk.settle();
    desk.studio.openProject(path);
    desk.settle();
    check(desk.film.script() == script && desk.film.targetSeconds() == 45 && desk.film.jobs().isEmpty(),
          "The story and planning length reopen, and nothing was requested");
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonStoryDesk");
    return runTests([&] {
        const auto screens = app.arguments().value(2);
        check(!screens.isEmpty() && QDir().mkpath(screens), "Screenshot folder");
        QTemporaryDir temp;
        Studio studio({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("cache"),
                       temp.filePath("config.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Launch story desk");
        Desk desk{studio, *studio.film(), {window, screens}};
        window->resize(1440, 900);
        waitFor([&] { return window->isExposed(); }, "Window exposed");
        desk.ui.click("newProject");
        desk.ui.click("createProject");
        desk.ui.click("skipSetup");
        // Each part writes its own story, so one failure does not hide the others.
        int failed = 0;
        for (auto part :
             {navigates, rearranges, estimates, reviews, compares, picksWriter, limits, fits, survives})
            failed += runTests([&] { part(desk); });
        check(!failed, "Every part of the story desk works");
    });
}

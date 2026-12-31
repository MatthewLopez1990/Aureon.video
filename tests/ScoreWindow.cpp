#include "Concert.hpp"
#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include "media/Music.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
using namespace aureon::desktop;
using namespace ui_test;
namespace {
bool inside(Screen ui, const char* name) {
    auto* item = ui.get(name);
    return item->mapRectToScene(item->boundingRect()).bottom() <= ui.window->height() - 4;
}
QString said(Screen ui, const char* name) { return ui.get(name)->property("text").toString(); }
void exercise(Studio& studio, Screen ui, const Stage& set, Concert& hall) {
    auto& film = *studio.film();
    const auto settle = [&] { waitFor([&] { return !studio.busy() && !film.working(); }, "Finished", making); };
    const bool mac = aureon::media::canLiftMusic();
    ui.window->resize(1440, 900);
    studio.createProject("Woods", studio.home());
    settle();
    ui.click("skipSetup");
    for (const auto& file : {set.forest, set.meadow}) {
        studio.reviewImport(QUrl::fromLocalFile(file));
        settle();
        studio.acceptImport(true);
        settle();
    }
    const auto openSheet = [&] {
        ui.click("roomSound");
        ui.click("openScore");
        ui.get("scorePerformer");
    };
    openSheet();
    // Without an account the built-in orchestra plays, and nothing is sent.
    check(ui.get("scorePerformer")->property("currentIndex") == 1 && said(ui, "makeScore") == "Make score" && said(ui, "scoreDisclosure").contains("Nothing is sent"),
          "The free orchestra needs nothing");
    check((ui.find("clearShots") != nullptr) == mac && (ui.find("takeMusicOut") != nullptr) == mac, "The shots’ own music is offered to leave");
    ui.capture("score-free");
    ui.get("scorePerformer")->setProperty("currentIndex", 0);
    waitFor([&] { return ui.find("scoreConnect") != nullptr; }, "The way to an account is shown");
    check(!ui.find("makeScore") && said(ui, "scoreIssue").contains("Connect fal"), "And why it is needed");
    ui.click("sheetClose");
    if (mac) {
        openSheet();
        ui.click("takeMusicOut");
        waitFor([&] { return film.scoring()["cleared"].toBool() && !studio.busy(); }, "The music leaves on its own", making);
        openSheet();
        check(!ui.find("takeMusicOut"), "It cannot leave twice");
        ui.click("ownMusic");
        waitFor([&] { return !film.scoring()["cleared"].toBool() && !studio.busy(); }, "And comes back", making);
    }

    film.saveConnection("fal", "Mock", {}, "fake-key");
    settle();
    film.setOnline(true);
    film.setBudget(.1);
    openSheet();
    check(ui.get("scorePerformer")->property("currentIndex") == 0, "With an account the best players come first");
    ui.click("scoreLimit");
    waitFor([&] { return ui.find("makeScore") != nullptr; }, "The limit can be raised here");
    check(said(ui, "makeScore").contains("Send & make score") && said(ui, "makeScore").contains("$0.60"), "The button says what is sent and what it costs");
    check(said(ui, "scoreDisclosure").contains("fal") && said(ui, "scoreDisclosure").contains("do not go there"), "So does the text above it");
    ui.get("scoreDirection")->setProperty("text", "Calm. End on one quiet note.");
    ui.capture("score-service");
    ui.window->resize(900, 610);
    QTest::qWait(150);
    check(inside(ui, "makeScore"), "The order fits a small window");
    ui.capture("score-compact");
    ui.window->resize(1440, 900);
    hall.finished = false;
    ui.click("makeScore");
    waitFor([&] { return hall.asked.size() == 1 && !studio.busy(); }, "The order goes out", making);
    openSheet();
    check(said(ui, "scoreIssue").contains("being played") && !ui.find("makeScore"), "One score at a time");
    ui.capture("score-underway");
    ui.click("sheetClose");
    hall.finished = true;
    waitFor([&] { return !film.score().isEmpty() && !studio.busy(); }, "The score goes into the film by itself", making);
    check(film.scoring()["cleared"].toBool() == mac && film.takes().isEmpty(), "In place of the music the shots came with");
    ui.click("roomSound");
    ui.capture("scored");
    film.setBudget(5);
    openSheet();
    check(said(ui, "scoreTitle") == film.score()["title"].toString() && said(ui, "makeScore").contains("change score"), "The next one starts from this");
    ui.capture("score-made");
    ui.click("sheetClose");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("ScoreWindow");
    return runTests([&] {
        const auto args = app.arguments();
        check(QDir().mkpath(args.at(2)), "Test area");
        Stage set(args.at(1));
        Concert hall(set, tune(13, .5, 3));
        Studio studio(set.paths(args.at(1)));
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        exercise(studio, {window, args.at(2)}, set, hall);
    });
}

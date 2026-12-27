#include "FoxWindow.hpp"

using namespace fox_test;
namespace {
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    // Opening Export checks the film and leads straight to the repair.
    ui.click("exportButton");
    fox.untilMade([&] { return ui.find("reviewFindings") != nullptr; }, "Check the film");
    ui.capture("export-check");
    ui.click("reviewFindings");
    ui.capture("film-check");
    // Leveling checks the new mix right away.
    ui.click("levelFinding1");
    fox.untilMade([&] { return ui.find("fixFinding0") && !ui.find("levelFinding1"); }, "Level the mix");
    const auto level = studio.filmCheck()["loudness"].toDouble();
    check(level > -18 && level < -13 && studio.limiting(), "The mix is close to online video, peaks held");
    ui.click("fixFinding0");
    // The sheet finds the step back by itself and repairs it for free.
    ui.get("showSpot0");
    ui.capture("fix-motion");
    ui.click("showSpot0");
    check(studio.player()->position() == 60, "Show the moment on the timeline");
    ui.click("smoothShot");
    fox.untilMade([&] { return studio.canUndo() && !ui.find("smoothShot"); }, "Smooth the motion");
    check(studio.duration() == 120, "The repair keeps the length");
    QTest::keyClick(ui.window, Qt::Key_P);
    waitFor([&] { return ui.get("motionReport")->property("text").toString().startsWith("No broken"); },
            "The repaired shot is clean, and P opens the sheet", making);
    check(studio.filmCheck().isEmpty(), "Old advice never describes a changed cut");
    check(!ui.find("askAboutShot"), "Offer ChatGPT only when it is connected");
    ui.click("sheetClose");
    fox.connect();

    // ChatGPT looks at the shot and fills in the change.
    ui.click("fixShotButton");
    fox.type("fixPrompt", "Evening snow: change the picture");
    ui.click("askAboutShot");
    ui.get("shotAdvice");
    waitFor([&] { return ui.find("fixQuote") && ui.get("fixQuote")->property("text").toString().contains("$"); },
            "Suggested change with a price");
    ui.capture("fix-change");
    ui.click("fixWhole");
    fox.type("fixPrompt", "Make it snow.");
    ui.click("changeShot");
    fox.untilMade([&] { return !film.review().isEmpty(); }, "Review the paid change");
    ui.capture("fix-review");
    check(service.orders == 0, "Nothing is ordered before approval");
    check(film.review()["prompt"].toString().startsWith("Make it snow."), "The typed words lead the order");
    service.hold = true;
    film.approveReview();
    waitFor([&] { return ui.find("clipWork-making") != nullptr; }, "The clip shows that it is being made");
    waitFor([&] { return ui.get("clipWorkText")->property("text").toString().startsWith("Making the new version"); },
            "And says what is happening");
    ui.capture("fix-making");
    service.hold = false;
    fox.untilMade([&] { return ui.find("useShotEdit") != nullptr; }, "Receive the new version");
    ui.capture("fix-ready");
    // Put the question aside. The clip keeps the finished version within reach.
    QTest::keyClick(ui.get("useShotEdit")->window(), Qt::Key_Escape);
    waitFor([&] { return !ui.find("useShotEdit") && ui.find("clipWork-ready"); }, "The clip waits for a decision");
    ui.capture("fix-waiting");
    ui.click("openClipWork");
    ui.click("useShotEdit");
    fox.untilMade([&] { return studio.preview()->frame(60).pixelColor(900, 100).red() > 200; },
                  "Use the new version");
    check(service.orders == 1 && studio.duration() == 120, "One order, same length");

    // When no repair can hide it, ChatGPT suggests making the shot again and writes the prompt.
    ui.click("fixShotButton");
    fox.type("fixPrompt", "Evening snow: it slips back, make it again");
    ui.click("askAboutShot");
    waitFor([&] { return ui.find("fixDetail") &&
                         ui.get("fixDetail")->property("text").toString().startsWith("Evening snow falls") &&
                         ui.get("fixQuote")->property("text").toString().contains("5 s"); },
            "A new take with a prompt and a price");
    ui.capture("fix-remake");
    fox.type("fixPrompt", "Keep the box moving right.");
    waitFor([&] { return !ui.find("shotAdvice"); }, "Old instructions never answer a new request");
    fox.type("fixDetail", "Evening snow falls as a box glides right.");
    ui.click("changeShot");
    fox.untilMade([&] { return !film.review().isEmpty(); }, "Review the new take");
    const auto order = film.review()["prompt"].toString();
    check(order.startsWith("Keep the box moving right.") && order.contains("Evening snow falls as a box"),
          "The request leads and the description follows");
    check(service.remakes == 0, "Nothing is ordered before approval");
    film.approveReview();
    fox.untilMade([&] { return ui.find("useShotEdit") != nullptr; }, "Receive the new take");
    ui.capture("remake-ready");
    ui.click("useShotEdit");
    fox.untilMade([&] { return studio.preview()->frame(0).pixelColor(900, 100).red() > 200; }, "Use the new take");
    check(service.remakes == 1 && studio.duration() == 120, "One order, same length");

    // Everything stays reachable on a small window.
    fox.resize(900, 610);
    QTest::keyClick(ui.window, Qt::Key_P);
    ui.click("fixPicture");
    fox.type("fixPrompt", "Make it snow.");
    ui.capture("fix-compact");
    // A request about the opening moves to a take that is free to begin another way.
    ui.click("sheetClose");
    QTest::keyClick(ui.window, Qt::Key_P);
    fox.type("fixPrompt", "The fox looks out too early, show the empty den first");
    waitFor([&] { return ui.get("newOpening")->property("active").toBool(); }, "Free the opening");
    ui.capture("fix-opening");
    ui.click("fixPicture");
    fox.type("fixPrompt", "Make it snow.");
    ui.click("changeShot");
    fox.untilMade([&] { return !film.review().isEmpty(); }, "Review from a small window");
    film.discardReview();
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "FixShotWindow", exercise);
}

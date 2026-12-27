#include "FoxWindow.hpp"

using namespace fox_test;
namespace {
// Before the edit: the chosen model stays until the filmmaker changes it, and a take that is almost
// right is tweaked in one sheet.
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    fox.connect();
    film.setBudget(20);
    film.prefer("motion", "fal.kling4");
    QTemporaryDir pictures;
    QImage face(640, 640, QImage::Format_RGB32);
    face.fill(QColor("#c0642a"));
    check(face.save(pictures.filePath("fox.png")), "Prepare a reference");
    film.addAsset("Character", "Red Fox", "A copper fox");
    fox.settle("Add a character");
    const auto id = film.assets().first().toMap()["id"].toString();
    film.importView(id, "Front", QUrl::fromLocalFile(pictures.filePath("fox.png")));
    fox.settle("Import its picture");
    for (const auto& view : film.views(id))
        if (const auto row = view.toMap(); !row["approved"].toBool() && !row["id"].toString().isEmpty())
            film.approveView(row["id"].toString());
    fox.settle("Approve it");

    ui.click("roomShots");
    ui.click("addShot");
    ui.get("shotPrompt")->setProperty("text", "Evening snow. @RedFox.front looks out of its den.");
    // This model works from words. The sheet says so, keeps it and offers one that takes pictures.
    ui.get("shotModelAdvice");
    check(ui.get("shotCreatorModel")->property("currentValue") == "fal.kling4" &&
              ui.find("createShotVideo"),
          "Keep the chosen model, ready to use");
    ui.capture("shot-advice");
    ui.click("shotModelAdviceSwitch");
    waitFor(
        [&] { return ui.get("shotCreatorModel")->property("currentValue") == "fal.kling4-reference"; },
        "Switch only when asked");
    check(!ui.find("shotModelAdvice"), "Nothing more to say");
    waitFor([&] { return ui.find("createShotVideo") != nullptr; }, "Ready to make");
    service.hold = true;
    ui.click("createShotVideo");
    waitFor([&] { return ui.find("makingTake") != nullptr; }, "The shot shows that a take is being made");
    ui.capture("shot-making");
    service.hold = false;
    fox.untilMade([&] { return film.takes().size() == 1; }, "Receive the take");
    check(film.defaults()["motion"] == "fal.kling4-reference" && service.films.size() == 1,
          "The model stays as it was left");
    check(!ui.find("makingTake"), "The mark leaves with the job");

    ui.click("tweakTake");
    fox.type("tweakWords", "Give the fox four legs, not five.");
    waitFor([&] { return ui.get("tweakQuote")->property("text").toString().contains("$") && ui.find("sendTweak"); },
            "A price before the order");
    ui.capture("tweak-edit");
    ui.click("sendTweak");
    fox.untilMade([&] { return film.takes().size() == 2; }, "Receive the changed take");
    check(service.films.last().first.endsWith("/edit") &&
              service.films.last().second["prompt"].toString().startsWith("Give the fox four legs, not five."),
          "The words lead the order");
    ui.capture("tweak-done");

    // Another opening cannot come from an edit, so the sheet offers another take with the same look.
    ui.click("tweakTake");
    fox.type("tweakWords", "Show the empty den first, then the fox looks out.");
    waitFor([&] { return ui.get("tweakLook")->property("active").toBool(); }, "Free the opening");
    check(ui.get("tweakDetail")->property("text").toString().contains("looks out of its den"), "Start from what it shows");
    ui.capture("tweak-look");
    ui.click("sendTweak");
    fox.untilMade([&] { return film.takes().size() == 3; }, "Receive another take");
    check(film.shots().size() == 1 && studio.clipCount() == 1, "One shot, three takes, and the cut is untouched");
    fox.resize(900, 610);
    ui.click("tweakTake");
    fox.type("tweakWords", "Make it dusk.");
    ui.capture("tweak-compact");
    ui.get("sendTweak");
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "TweakWindow", exercise);
}

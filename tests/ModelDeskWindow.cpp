#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <atomic>

// Choosing a video model and directing a shot, with accounts that exist only in this test.
using namespace aureon;
using namespace aureon::desktop;
using namespace ui_test;
namespace {
struct TestVault final : providers::Vault {
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override { return "test-key"; }
};
struct Desk {
    Studio& studio;
    Film& film;
    Screen ui;
    std::atomic_int& sent;
    void settle(const char* reason) const {
        waitFor([&] { return !studio.busy() && !film.working(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    QString text(const char* name) { return ui.get(name)->property("text").toString(); }
    void reads(const char* name, const QString& words) {
        waitFor(
            [&] {
                auto* item = ui.find(name);
                return item && item->property("text").toString().contains(words);
            },
            (std::string(name) + " says " + words.toStdString()).c_str());
    }
    void gone(const char* name) {
        waitFor([&] { return !ui.find(name); }, (std::string(name) + " is gone").c_str());
    }
    QStringList listed() {
        QStringList ids;
        for (const auto& row : ui.get("deskModels")->property("model").toList())
            ids << row.toMap()["id"].toString();
        return ids;
    }
    QString chosen() const { return film.defaults()["motion"].toString(); }
};

void prepare(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    ui.window->resize(1360, 834);
    waitFor([&] { return ui.window->isExposed(); }, "Show the window");
    ui.click("newProject");
    ui.click("createProject");
    ui.click("skipSetup");
    desk.settle("Create a project");
    film.saveConnection("fal", "Test", {}, "test-key");
    desk.settle("Save a pretend fal account");
    film.saveConnection("luma", "Test", {}, "test-key");
    waitFor([&] { return !studio.busy(); }, "Save a pretend unpriced account");
    film.setOnline(true);
    film.setBudget(1);
    film.addAsset("Character", "Red Fox", "A copper fox");
    desk.settle("Add a character");
    QTemporaryDir pictures;
    QImage face(320, 320, QImage::Format_RGB32);
    const auto id = film.assets().first().toMap()["id"].toString();
    for (const auto* view : {"Front", "Profile", "Back"}) {
        face.fill(QColor::fromHsv(20 + 90 * (view[0] % 4), 160, 190));
        const auto path = pictures.filePath(QString(view) + ".png");
        check(face.save(path), "Paint a reference");
        film.importView(id, view, QUrl::fromLocalFile(path));
        desk.settle("Import a reference");
        for (const auto& row : film.views(id))
            if (const auto v = row.toMap(); !v["approved"].toBool() && !v["id"].toString().isEmpty())
                film.approveView(v["id"].toString());
        desk.settle("Approve a reference");
    }
    film.storeShot({}, "First snow", "A fox steps into the snow.", 5);
    desk.settle("Write a shot");
    film.prefer("motion", "fal.kling4");
    ui.click("roomShots");
    ui.get("videoModel");
}

void fitting(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    ui.click("fit-videoModel");
    ui.capture("model-desk");
    check(desk.text("deskLength") == "5 s", "Start from the length of this shot");
    auto ids = desk.listed();
    check(ids.contains("fal.wan3") && ids.contains("fal.kling4"),
          "Models that make five seconds from words");
    check(!ids.contains("fal.ltx") && !ids.contains("fal.wan3-start"),
          "Hide other lengths and models that need a picture");
    // Cheapest first. Free storyboards are not a video model, so they never take the badge.
    check(ids.indexOf("fal.wan3") < ids.indexOf("fal.kling") &&
              desk.text("deskTag-fal.wan3") == "Lowest cost",
          "Order by cost and mark the cheapest");
    check(desk.text("deskPrice-fal.wan3") == "$0.25" &&
              desk.text("deskMath-fal.wan3") == "5 s × $0.05/s",
          "Show how the estimate is made");
    check(desk.text("deskSummary").contains("$1.00 left"), "Show what is left in the project limit");

    ui.click("deskFits");
    waitFor([&] { return desk.listed().contains("fal.ltx"); }, "Show every connected model");
    ids = desk.listed();
    check(ids.last() != "fal.ltx" || ids.contains("luma.ray"), "Unpriced models are listed too");
    ui.get("deskSearch")->setProperty("text", "LTX 2.3 Fast");
    desk.reads("deskFact-fal.ltx", "6–20 s");
    check(desk.text("deskMath-fal.ltx") == "6 s × $0.06/s", "Price the closest length it can make");
    desk.reads("deskFact-fal.ltx-start", "Needs a picture");
    desk.reads("deskFact-fal.ltx-start", "closest is 6 s"); // Every reason, not only the first.
    ui.capture("model-desk-reasons");
    ui.get("deskSearch")->setProperty("text", "");
    ui.click("deskFits");

    check(desk.listed().contains("luma.ray"), "An unpriced model can still fit");
    ui.click("deskAffordable");
    waitFor([&] { return !desk.listed().contains("fal.kling4"); }, "Hide models over the limit");
    check(!desk.listed().contains("luma.ray") && desk.listed().contains("fal.wan3"),
          "An active limit blocks unpriced models as well");
    ui.click("deskMoreTakes");
    ui.click("deskMoreTakes");
    ui.click("deskMoreTakes");
    desk.reads("deskPrice-fal.wan3", "$1.00");
    check(desk.text("deskMath-fal.wan3") == "4 takes × 5 s × $0.05/s", "Plan several takes");
    ui.click("deskMoreTakes");
    waitFor([&] { return !desk.listed().contains("fal.wan3"); }, "Five takes no longer fit the limit");
    for (int i = 0; i < 4; ++i)
        ui.click("deskFewerTakes");
    ui.click("deskAffordable");

    ui.click("deskSound");
    waitFor([&] { return !desk.listed().contains("fal.wan"); }, "Leave out models without sound");
    check(desk.listed().contains("fal.muse2") && desk.text("deskPrice-fal.kling") == "$0.63",
          "Include the sound rate, and models that always make sound");
    ui.click("deskSound");
    ui.click("deskLonger");
    waitFor([&] { return desk.listed().contains("fal.ltx"); }, "Six seconds brings other models");
    check(desk.text("deskLengthNote").contains("5 s") && film.shots().first().toMap()["seconds"] == 5,
          "Trying a length leaves the shot alone");
    ui.click("deskShorter");
    ui.click("deskByElo");
    waitFor([&] { return desk.listed().first() == "fal.muse2"; },
            "Highest score first, in one benchmark");
    check(desk.text("deskTag-fal.muse2") == "Top Elo", "Mark the best rated");
    ui.click("deskByCost");
    check(desk.chosen() == "fal.kling4", "Looking around never changes the model");
}

void comparing(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    for (const auto* id : {"deskPin-fal.wan3", "deskPin-fal.muse2", "deskPin-fal.kling"}) {
        auto* list = ui.get("deskModels");
        const auto wanted = QString(id).mid(8);
        QMetaObject::invokeMethod(list, "positionViewAtIndex",
                                  Q_ARG(int, int(desk.listed().indexOf(wanted))), Q_ARG(int, 4));
        ui.click(id);
    }
    check(desk.text("deskCompare") == "Compare 3", "Shortlist three");
    ui.click("deskCompare");
    desk.reads("compare-fal.wan3-Estimate", "$0.25");
    desk.reads("compare-fal.kling-With sound", "$0.63");
    desk.reads("compare-fal.muse2-Elo", "1260");
    desk.reads("compare-fal.muse2-Length", "4–30 s");
    desk.reads("compare-fal.wan3-Pictures", "Words only");
    desk.reads("compare-fal.wan3-Takes in limit", "4");
    ui.capture("model-compare");
    ui.window->resize(900, 610);
    ui.capture("model-compare-small");
    ui.click("compareUse-fal.wan3");
    waitFor([&] { return desk.chosen() == "fal.wan3"; }, "Use a compared model");
    ui.click("deskBack");
    waitFor([&] { return desk.chosen() == "fal.kling4"; }, "Go back to the model before");
    ui.click("deskCompare");
    ui.capture("model-desk-small");
    ui.click("deskDone");
    desk.gone("deskModels");
    ui.window->resize(1360, 834);
    ui.click("fit-videoModel");
    check(desk.text("deskCompare") == "Compare 3", "The shortlist waits while the project is open");
    ui.click("deskDone");
    desk.gone("deskModels");
}

void dropdown(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    const auto count = film.choices("motion").size();
    auto* picker = ui.get("videoModel");
    check(picker->property("count").toInt() == count, "The list keeps every connected model");
    ui.click("videoModel");
    desk.reads("modelFact-fal.muse2", "4–30 s");
    desk.reads("modelFact-fal.kling4", "spending limit"); // What stops it comes before what it can do.
    ui.capture("model-list");
    QVariant told;
    const QVariantMap editor{{"minimum", 3}, {"maximum", 30}, {"referenceMode", "edit"}, {"limit", 0}};
    check(QMetaObject::invokeMethod(picker, "facts", Q_RETURN_ARG(QVariant, told),
                                    Q_ARG(QVariant, editor)) &&
              told.toString().contains("Works from this clip"),
          "A model that edits a clip is not described as words only");
    ui.click("fitList-videoModel");
    ui.get("deskModels");
    ui.click("deskDone");
    desk.gone("deskModels");
    check(desk.chosen() == "fal.kling4", "Opening the desk from the list changes nothing");
}

void directing(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    ui.click("addShot");
    auto* words = ui.get("shotPrompt");
    ui.get("shotSeconds")->setProperty("text", "7");
    words->setProperty("text", "A fox waits by the gate.");
    const auto* fit = ui.get("shotCreatorModel");
    check(fit->property("words") == words->property("text") && fit->property("length").toInt() == 7,
          "Use the unsaved direction and timing when fitting models");
    ui.get("shotSeconds")->setProperty("text", "5");
    ui.click("shotPrompt-add-Camera");
    ui.click("shotPrompt-phrase-The camera slowly pushes in.");
    check(words->property("text") == "A fox waits by the gate. The camera slowly pushes in.",
          "Add a camera move");
    desk.gone("shotPrompt-add-Camera");
    ui.capture("direct-shot");
    ui.click("shotPrompt-undo");
    check(words->property("text") == "A fox waits by the gate.", "Take the last change back");
    desk.gone("shotPrompt-undo");

    words->setProperty("text", "The camera pushes in and pans left. Cut to the den.");
    desk.reads("shotPrompt-check", "One camera move");
    desk.reads("shotPrompt-check", "one continuous shot");
    words->setProperty("text", "A fox waits by the gate with no people around.");
    desk.reads("shotPrompt-check", "what is there");
    words->setProperty("text", "A fox waits by the gate.");
    desk.gone("shotPrompt-check");

    // Exactly what the chosen model receives.
    words->setProperty("text", "@RedFox waits by the gate.");
    desk.reads("shotPrompt-sends", "words only");
    desk.reads("shotPrompt-sends", "3 pictures stay here");
    film.prefer("motion", "fal.kling4-start");
    desk.reads("shotPrompt-sends", "3 pictures attached  ·  room for 1");
    ui.capture("too-many-pictures");
    ui.click("shotPrompt-keep");
    check(words->property("text") == "@RedFox.front waits by the gate.",
          "Keep only the opening picture");
    desk.reads("shotPrompt-sends", "#1 opens the shot");
    film.prefer("motion", "fal.kling4-reference");
    desk.reads("shotPrompt-sends", "room for 9 more");
    ui.click("shotPrompt-view-RedFox");
    ui.capture("choose-view");
    ui.click("shotPrompt-view-RedFox-Back");
    check(words->property("text") == "@RedFox.back waits by the gate.",
          "Change the angle without typing");
    ui.click("shotPrompt-asset-RedFox");
    check(!words->property("text").toString().contains("@"), "Detach the subject");
    ui.click("shotPrompt-undo");
    check(words->property("text") == "@RedFox.back waits by the gate.", "Attach it again");
    film.prefer("motion", "fal.wan3-start");
    words->setProperty("text", "Snow falls.");
    desk.reads("shotPrompt-sends", "Attach a picture");
    words->setProperty("text", QString("snow ").repeated(720));
    desk.reads("shotPrompt-sends", "99 characters too long");
    film.prefer("motion", "fal.kling4");
}

void refining(Desk& desk) {
    auto& [studio, film, ui, sent] = desk;
    film.setHandoff("chatgpt", true);
    film.prefer("writer", "web.chatgpt");
    auto* words = ui.get("shotPrompt");
    words->setProperty("text", "Snow falls.");
    check(desk.text("polishVideo") == "Refine prompt", "Offer a refinement");
    emit film.promptAccepted("videoPrompt", "Snow falls slowly at dusk.");
    check(words->property("text") == "Snow falls slowly at dusk." &&
              desk.text("polishVideo") == "Undo refine",
          "Accept the refinement and keep a way back");
    ui.capture("refined");
    ui.click("polishVideo");
    check(words->property("text") == "Snow falls." && desk.text("polishVideo") == "Refine prompt",
          "Put my own words back");
    emit film.promptAccepted("videoPrompt", "Snow falls slowly at dusk.");
    words->setProperty("text", "Snow falls slowly at dusk, then stops.");
    check(desk.text("polishVideo") == "Refine prompt", "An edit starts a new round");
    ui.click("cancelShot");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("ModelDesk");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        std::atomic_int sent = 0;
        auto runtime = std::make_shared<providers::Runtime>();
        runtime->vault = std::make_shared<TestVault>();
        runtime->clients = {temp.path() + "/signins", {}, {}, {}};
        runtime->wire = [&](const providers::Packet&, const media::Work&) {
            ++sent;
            return providers::Reply{500, {}, 0};
        };
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache",
                       temp.path() + "/prefs.ini", runtime});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        Desk desk{studio, *studio.film(), {window, args.at(2)}, sent};
        const auto part = args.value(3); // Name one part to run it alone.
        try {
            prepare(desk);
            if (part.isEmpty() || part == "choose") {
                fitting(desk);
                comparing(desk);
                dropdown(desk);
            }
            if (part.isEmpty() || part == "direct") {
                directing(desk);
                refining(desk);
            }
        } catch (const std::exception&) {
            desk.ui.capture("failed-" + part); // What the filmmaker would have seen.
            throw;
        }
        check(sent == 0 && desk.film.jobs().isEmpty(), "Nothing is sent and nothing is ordered");
    });
}

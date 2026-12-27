#include "Screen.hpp"
#include "apps/desktop/Dictation.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace aureon::desktop;
using namespace ui_test;
namespace {
struct Memory final : aureon::providers::Vault {
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override { return {}; }
};
struct Microphone final : SpeechInput {
    Sink events;
    int starts = 0, stops = 0, cancels = 0;
    void begin(Sink output) override {
        ++starts;
        events = std::move(output);
    }
    void stop() override { ++stops; }
    void cancel() override { ++cancels; }
};
void run(Studio& studio, Screen ui, Dictation& voice, Microphone& mic) {
    auto* w = ui.window;
    w->resize(1040, 696);
    waitFor([&] { return w->isExposed(); }, "Window visible");
    ui.click("newProject");
    check(mic.starts == 0, "No microphone access until requested");
    ui.click("dictate-projectName");
    mic.events({SpeechUpdate::Started});
    mic.events({SpeechUpdate::Final, "Sunset"});
    waitFor([&] { return ui.get("projectName")->property("text") == "Sunset"; },
            "Dictation replaces selected project name");
    check(!ui.find("stopDictation"), "Name dialog closed synchronously");
    ui.click("createProject");
    ui.capture("after-create");
    waitFor([&] { return !studio.busy() && studio.editing(); }, "Create with dictated name");
    ui.click("service-fal");
    check(!ui.find("dictate-accountSecret") && ui.find("dictate-accountLabel"),
          "Account names are dictatable but keys are excluded");
    ui.click("allServices");
    ui.click("skipSetup");
    waitFor([&] { return !studio.busy() && studio.editing(); }, "Story opens");
    auto* text = ui.get("storyText");
    text->setProperty("text", "The boat arrives.");
    auto* input = qvariant_cast<QObject*>(text->property("input"));
    check(input && input->setProperty("cursorPosition", 4), "Caret after The");
    check(!ui.find("dictate-budgetDollars"), "Numeric controls have no microphone");
    ui.capture("story");
    ui.click("dictate-storyText");
    const auto previous = mic.events;
    mic.events({SpeechUpdate::Started});
    mic.events({SpeechUpdate::Level, {}, .65});
    mic.events({SpeechUpdate::Partial, "little blue"});
    waitFor([&] { return voice.words() == "little blue"; }, "Live transcript");
    check(text->property("text") == "The boat arrives.", "Live text has not changed the story");
    ui.capture("listening");
    ui.click("stopDictation");
    check(mic.stops == 1 && voice.state() == "finishing", "Stops capturing while finalizing");
    mic.events({SpeechUpdate::Final, "little blue"});
    waitFor([&] { return text->property("text") == "The little blue boat arrives."; },
            "Insert at caret with spacing");
    check(!voice.target(), "Microphone session ends after the final transcript");
    ui.click("dictate-storyText");
    mic.events({SpeechUpdate::Started});
    check(mic.starts == 3 && voice.target() == input, "Start the next recording immediately");
    mic.events({SpeechUpdate::Partial, "Discard this."});
    check(QTest::qWaitFor([&] { return ui.find("cancelDictation") && ui.find("stopDictation"); }),
          "Cancellation controls appear with a partial result");
    QTest::qWait(32);
    ui.click("cancelDictation");
    check(!voice.target() && voice.state() == "idle", "Stop listening immediately on cancel");
    previous({SpeechUpdate::Final, "Old text"});
    mic.events({SpeechUpdate::Final, "Discard this."});
    QTest::qWait(100);
    check(text->property("text") == "The little blue boat arrives." && !voice.target(),
          "Cancellation and late replies leave the story unchanged");
    ui.click("dictate-storyText");
    mic.events({SpeechUpdate::Failure, "Allow microphone access in System Settings."});
    waitFor([&] { return voice.state() == "error"; }, "Explain denial");
    ui.capture("permission-error");
    ui.click("cancelDictation");
    check(!voice.target() && !studio.film()->canPlanShots(),
          "Closing permission warning cannot skip assets");
    ui.click("roomAssets");
    waitFor([&] { return w->property("room") == "Assets" && !studio.busy(); }, "Finish story autosave");
    check(!studio.film()->canPlanShots() && studio.film()->suggestion().isEmpty(),
          "Visiting Assets cannot trigger planning");
    waitFor([&] { return ui.point("newAsset").y() > ui.point("goToShots").y() + 40; },
            "The new reference control is below the navigation bar");
    ui.click("newAsset");
    check(!studio.film()->canPlanShots(), "Adding a reference cannot skip assets");
    ui.capture("asset-name");
    ui.get("dictate-assetName");
    ui.click("dictate-assetNotes");
    mic.events({SpeechUpdate::Started});
    mic.events({SpeechUpdate::Final, "White sails."});
    waitFor([&] { return ui.get("assetNotes")->property("text") == "White sails."; },
            "Asset prompt accepts dictation");
    ui.click("cancelAsset");
    ui.click("roomShots");
    waitFor([&] { return w->property("room") == "Shots"; }, "Open board");
    waitFor([&] { return ui.point("addShot").y() > 125; }, "The board layout is ready");
    ui.click("addShot");
    ui.capture("shot-name");
    ui.get("dictate-shotPrompt");
    ui.click("cancelShot");
    auto& film = *studio.film();
    film.saveConnection("fal", "Test", "", "offline-test");
    waitFor([&] { return !studio.busy(); }, "Simulated account");
    film.setOnline(true);
    film.prefer("sound", "fal.sfx");
    ui.click("roomSound");
    ui.get("dictate-soundPrompt");
    check(!voice.target() && mic.cancels >= 4, "Capture is released in every flow");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonDictationTest");
    return runTests([&] {
        const auto args = app.arguments();
        QTemporaryDir tmp;
        check(tmp.isValid() && QDir().mkpath(args.at(2)), "Scratch");
        auto runtime = std::make_shared<aureon::providers::Runtime>();
        runtime->vault = std::make_shared<Memory>();
        Studio studio(
            {args[1], tmp.filePath("movies"), tmp.filePath("cache"), tmp.filePath("cfg.ini"), runtime});
        auto capture = std::make_unique<Microphone>();
        auto& mic = *capture;
        Dictation dictation(std::move(capture));
        QQmlApplicationEngine engine;
        auto* w = openWindow(engine, studio, &dictation);
        check(w, "Window available");
        run(studio, {w, args[2]}, dictation, mic);
    });
}

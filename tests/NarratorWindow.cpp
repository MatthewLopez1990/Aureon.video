#include "Narrators.hpp"
#include "Screen.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include "media/Voice.hpp"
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
void openByName(Screen ui) {
    auto* w = ui.window;
    w->requestActivate();
    waitFor([&] { return w->isActive(); }, "Window ready");
    QTest::keyClick(w, Qt::Key_K, Qt::ControlModifier);
    waitFor([&] { return ui.get("findTool")->hasActiveFocus(); }, "Search ready");
    for (const auto letter : QString("VOICEOVER"))
        QTest::keyClick(w, Qt::Key(letter.unicode()));
    QTest::qWait(100);
    QTest::keyClick(w, Qt::Key_Return);
}
void exercise(Studio& studio, Screen ui, const Recordings& heard, Studios& service) {
    auto& film = *studio.film();
    const auto settle = [&] { waitFor([&] { return !studio.busy() && !film.working(); }, "Finished", making); };
    ui.window->resize(1440, 900);
    studio.trySample();
    settle();
    for (const auto& [file, at] : {std::pair{heard.harbor, 0}, {heard.dawn, 310}}) {
        studio.reviewImport(QUrl::fromLocalFile(file), false, at);
        settle();
        studio.acceptImport(true);
        settle();
    }
    ui.click("roomSound");
    ui.capture("sound-room");
    ui.click("openNarrator");
    ui.get("narratorLine-2");
    check(ui.get("narratorIssue")->property("text").toString().contains("Connect fal") && !ui.find("recordNarration"), "Without an account the way to one is shown");
    ui.capture("narrator-unconnected");
    ui.get("narratorVoice")->setProperty("currentIndex", film.readyVoices().size() + 1);
    waitFor([&] { return ui.find("recordNarration") != nullptr; }, "This Mac can always read");
    check(ui.get("recordNarration")->property("text") == "Read 3 lines" && ui.get("narratorDisclosure")->property("text").toString().contains("Nothing is sent"),
          "The free voice says that nothing leaves the Mac");
    ui.click("sheetClose");

    film.saveConnection("fal", "Mock", {}, "fake-key");
    settle();
    film.setOnline(true);
    film.setBudget(.001);
    openByName(ui);
    ui.get("narratorLine-2");
    check(ui.get("narratorVoice")->property("currentIndex") == 0 && ui.get("narratorSpeaker-0")->property("active").toBool(), "The film's own narrator is offered first");
    ui.click("narratorLimit");
    waitFor([&] { return ui.find("recordNarration") != nullptr; }, "The limit can be raised here");
    check(ui.get("recordNarration")->property("text").toString().contains("Send & record 3 lines") && ui.get("recordNarration")->property("text").toString().contains("$0.0"),
          "The button says what is sent and what it costs");
    ui.click("narratorLine-2");
    auto* text = ui.get("narratorText-1");
    text->setProperty("text", "Boats wait for morning.");
    waitFor([&] { return ui.get("recordNarration")->property("text").toString().contains("2 lines"); }, "Leaving a line out changes the order");
    ui.capture("narrator");
    ui.window->resize(900, 610);
    QTest::qWait(150);
    check(inside(ui, "recordNarration"), "The order fits a small window");
    ui.capture("narrator-compact");
    ui.window->resize(1440, 900);
    ui.click("recordNarration");
    waitFor([&] { return film.narration()["narrated"].toBool() && !studio.busy(); }, "The new voice goes into the film by itself", making);
    check(service.asked.size() == 2 && studio.dialogue()->phrase(0, studio.dialogue()->wordCount() - 1) == "The harbor sleeps. Boats wait for morning. Morning will come.",
          "Only the chosen lines changed");
    ui.capture("narrated");
    ui.click("roomSound");
    ui.click("openNarrator");
    ui.get("narratorLine-2");
    check(ui.get("recordNarration")->property("text") == "Put this voice in the film", "Lines that were recorded are not ordered again");
    ui.capture("narrator-done");
    ui.click("originalVoices");
    waitFor([&] { return !film.narration()["narrated"].toBool() && !studio.busy(); }, "The original voices come back");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("NarratorWindow");
    return runTests([&] {
        const auto args = app.arguments();
        QTemporaryDir temp;
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        if (!aureon::media::canLiftVoices())
            return;
        const Recordings heard(temp.path());
        Studios service;
        service.line = heard.line;
        auto runtime = std::make_shared<aureon::providers::Runtime>();
        runtime->vault = std::make_shared<Memory>();
        runtime->wire = [&](const aureon::providers::Packet& packet, const aureon::media::Work&) { return service.answer(packet); };
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/preferences.ini", runtime, heard.ears});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        exercise(studio, {window, args.at(2)}, heard, service);
    });
}

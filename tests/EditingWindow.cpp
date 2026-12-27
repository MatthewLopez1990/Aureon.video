// Everyday editing through the real window: pointer, keyboard, transcript, captions and export.
#include "Screen.hpp"
#include "Voice.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
struct Desk {
    Studio& studio;
    Screen ui;
    void present() {
        // A popup can publish controls before its first layout has reached the display.
        QSignalSpy frames(ui.window, &QQuickWindow::frameSwapped);
        ui.window->update();
        waitFor([&] { return !frames.isEmpty(); }, "Display the updated layout");
    }
    void idle(const char* reason) {
        waitFor([&] { return !studio.busy(); }, reason);
        QTest::qWait(30);
        check(studio.error().isEmpty(), std::string(reason) + ": " + studio.error().toStdString());
    }
    void key(Qt::Key code, Qt::KeyboardModifiers held, const char* reason) {
        QTest::keyClick(ui.window, code, held);
        QTest::qWait(30);
        idle(reason);
    }
    void press(const char* name, const char* reason) {
        ui.click(name);
        idle(reason);
    }
    QVariantMap part(const char* name) { return studio.selectedPart()[name].toMap(); }
    int at() { return studio.selectedPart()["at"].toInt(); }
    void seek(int frame) {
        studio.player()->seek(frame);
        waitFor([&] { return studio.player()->position() == frame; }, "Move the playhead");
    }
    void undoTo(qint64 clips) {
        for (int i = 0; i < 12 && studio.clipCount() != clips; ++i) {
            studio.undo();
            idle("Undo");
        }
        check(studio.clipCount() == clips, "Undo returns to the earlier cut");
    }
};
void keyboard(Desk desk) {
    auto& [studio, ui] = desk;
    desk.seek(96);
    desk.key(Qt::Key_S, {}, "Split at the playhead");
    check(studio.clipCount() == 2 && desk.at() == 96, "Two shots");
    desk.key(Qt::Key_C, Qt::ControlModifier, "Copy");
    desk.key(Qt::Key_V, Qt::ControlModifier, "Paste");
    check(studio.clipCount() == 3, "Paste with the keyboard");
    desk.key(Qt::Key_D, Qt::ControlModifier, "Duplicate");
    check(studio.clipCount() == 4, "Duplicate with the keyboard");
    desk.key(Qt::Key_Home, {}, "Start");
    desk.key(Qt::Key_Down, {}, "Next cut");
    check(studio.player()->position() == 96, "Down goes to the next cut");
    desk.key(Qt::Key_Up, {}, "Previous cut");
    check(studio.player()->position() == 0, "Up goes to the previous cut");
    desk.undoTo(2);
    // Q removes what is before the playhead and W what is after it.
    ui.click("selectFirstClip");
    desk.seek(24);
    desk.key(Qt::Key_Q, {}, "Trim the start");
    check(studio.duration() == 216 && studio.first() == 24, "Q trims to the playhead");
    studio.undo();
    desk.idle("Undo Q");
    ui.click("selectFirstClip");
    desk.seek(48);
    desk.key(Qt::Key_W, {}, "Trim the end");
    check(studio.duration() == 192 && studio.end() == 48, "W trims to the playhead");
    studio.undo();
    desk.idle("Undo W");
}
void proShortcuts(Desk desk) {
    auto& [studio, ui] = desk;
    desk.key(Qt::Key_B, {}, "Activate Blade tool");
    check(ui.window->property("bladeMode").toBool(), "B turns on blade mode");
    ui.click("selectFirstClip");
    desk.idle("Blade splits clicked clip");
    check(studio.clipCount() == 3, "Clicking a clip in blade mode splits it");
    desk.key(Qt::Key_A, {}, "Return to Select tool");
    check(!ui.window->property("bladeMode").toBool(), "A exits blade mode");
    studio.undo();
    desk.idle("Undo blade split");
    check(studio.clipCount() == 2, "Undo restores two clips after blade split");

    auto* snap = ui.get("snapToggle");
    const bool snapBefore = snap->property("active").toBool();
    desk.key(Qt::Key_N, {}, "Toggle snapping");
    check(snap->property("active").toBool() != snapBefore, "N toggles snapping");
    desk.key(Qt::Key_N, {}, "Restore snapping");
    check(snap->property("active").toBool() == snapBefore, "Second N restores snapping");

    const bool rippleBefore = ui.window->property("ripple").toBool();
    desk.key(Qt::Key_R, {}, "Toggle ripple");
    check(ui.window->property("ripple").toBool() != rippleBefore, "R toggles ripple");
    desk.key(Qt::Key_R, {}, "Restore ripple");
    check(ui.window->property("ripple").toBool() == rippleBefore, "Second R restores ripple");

    desk.seek(20);
    desk.key(Qt::Key_M, {}, "Add marker");
    check(studio.markers().size() == 1, "M adds a marker at the playhead");
    desk.key(Qt::Key_M, {}, "Remove marker");
    check(studio.markers().isEmpty(), "M removes the marker at the playhead");

    const qreal fitWidth = ui.get("selectFirstClip")->width();
    desk.key(Qt::Key_Equal, {}, "Zoom in with =");
    waitFor([&] { return ui.get("selectFirstClip")->width() > fitWidth * 1.1; },
            "= zooms timeline in");
    desk.key(Qt::Key_Z, Qt::ShiftModifier, "Fit timeline with Shift+Z");
    waitFor([&] { return ui.get("selectFirstClip")->width() <= fitWidth * 1.05; },
            "Shift+Z zooms to fit");

    studio.selectClip(studio.visibleParts(100, 240).first().toMap()["id"].toString());
    desk.idle("Select second clip");
    const int at0 = desk.at();
    desk.key(Qt::Key_Period, {}, "Nudge clip right 1 frame");
    check(desk.at() == at0 + 1, "Period nudges selected clip right by 1 frame");
    desk.key(Qt::Key_Comma, {}, "Nudge clip left 1 frame");
    check(desk.at() == at0, "Comma nudges selected clip left by 1 frame");
    studio.undo();
    desk.idle("Undo nudge left");
    studio.undo();
    desk.idle("Undo nudge right");

    studio.selectClip(studio.visibleParts(100, 240).first().toMap()["id"].toString());
    desk.idle("Select second clip for dissolve");
    desk.key(Qt::Key_T, Qt::ControlModifier, "Apply default dissolve");
    check(studio.selectedPart()["dissolve"].toInt() > 0, "Ctrl+T applies dissolve");
    studio.undo();
    desk.idle("Undo dissolve");
}
void focusReturns(Desk desk) {
    auto& [studio, ui] = desk;
    ui.click("selectFirstClip");
    ui.window->setProperty("inspectorPage", "Clip");
    if (!ui.find("clipSpeed")) {
        ui.click("panelsButton");
        ui.click("inspectorChoice");
    }
    desk.present();
    ui.click("clipSpeed");
    check(ui.window->property("typing").toBool(), "The speed field takes the keyboard");
    ui.click("selectFirstClip");
    check(!ui.window->property("typing").toBool(), "Clicking the timeline returns editing keys");
    ui.click("clipSpeed");
    desk.key(Qt::Key_Escape, {}, "Leave the field");
    check(!ui.window->property("typing").toBool(), "Esc returns editing keys");
    // Choosing from a list with the mouse must not leave the keyboard on the list.
    ui.capture("clip-page");
    const auto clips = studio.clipCount();
    ui.click("selectFirstClip");
    QTest::mouseClick(ui.window, Qt::RightButton, Qt::NoModifier, ui.point("selectFirstClip"));
    waitFor([&] { return ui.find("copyClip") != nullptr; }, "Clip menu");
    ui.capture("clip-menu");
    desk.key(Qt::Key_Delete, {}, "Delete with a menu open");
    check(studio.clipCount() == clips, "An open menu keeps the keyboard");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return ui.find("copyClip") == nullptr; }, "Close the menu");
    check(studio.selected(), "Esc closes the menu and keeps the selection");
}
void pace(Desk desk) {
    auto& [studio, ui] = desk;
    ui.click("selectFirstClip");
    ui.click("fitDuration");
    auto* duration = ui.get("durationFrames");
    auto* seconds = ui.get("durationSeconds");
    auto* ripple = ui.get("durationRipple");
    desk.present();
    const auto ripplePoint = ui.point("durationRipple");
    check(ripple->property("checked").toBool(), "Fit duration starts with the timeline ripple mode");
    seconds->setProperty("text", "6.25");
    QMetaObject::invokeMethod(seconds, "textEdited");
    check(duration->property("text") == "150", "The seconds field uses the timeline rate");
    duration->setProperty("text", "151");
    QMetaObject::invokeMethod(duration, "textEdited");
    check(seconds->property("text") == studio.seconds(151) &&
              ui.get("durationPlan")->property("text").toString().contains("151 frames"),
          "Review an exact duration before retiming");
    desk.present();
    check(ui.point("durationRipple") == ripplePoint,
          "The longer summary keeps the ripple checkbox in place");
    QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, ripplePoint);
    waitFor([&] { return !ripple->property("checked").toBool() && !ui.find("applyDuration"); },
            "Protect a following clip when ripple is off");
    desk.present();
    check(ui.point("durationRipple") == ripplePoint, "The overlap warning keeps the checkbox in place");
    ui.click("durationRipple");
    ui.capture("fit-duration");
    desk.press("applyDuration", "Fit duration");
    check(studio.duration() == 295 && studio.selectedPart()["frames"] == 151 &&
              studio.selectedPart()["soundEnd"].toInt() - studio.selectedPart()["soundFirst"].toInt() ==
                  151,
          "Ripple moves the next clip by precisely 55 frames");
    studio.undo();
    desk.idle("Undo fit");
    check(studio.duration() == 240 && studio.selectedPart()["speed"] == 100,
          "The original clip and rate return with one undo");
    desk.press("speed200", "Double speed");
    check(studio.duration() == 192 && studio.selectedPart()["speed"] == 200,
          "Fast clip takes half the time");
    desk.press("speed100", "Normal speed");
    check(studio.duration() == 240, "Speed can be restored");
    studio.player()->seek(studio.player()->position());
    studio.selectClip(studio.visibleParts(100, 240).first().toMap()["id"].toString());
    desk.idle("Select the second shot");
    auto* list = ui.get("dissolveLength");
    check(list->isEnabled(), "Shots that touch can dissolve");
    list->forceActiveFocus();
    studio.setDissolve(12);
    desk.idle("Dissolve");
    check(studio.selectedPart()["dissolve"] == 12 && list->property("currentIndex") == 2,
          "The list shows the dissolve");
    ui.capture("dissolve");
    studio.undo();
    desk.idle("Undo the dissolve");
    studio.undo();
    desk.idle("Undo the speed");
    studio.undo();
    desk.idle("Undo the speed");
}
void pointer(Desk desk) {
    auto& [studio, ui] = desk;
    auto drag = [&](QPoint by, const char* reason) {
        const auto from = ui.point("selectFirstClip");
        QTest::mousePress(ui.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 6; ++step)
            QTest::mouseMove(ui.window, from + by * step / 6, 12);
        QTest::qWait(40);
        ui.capture(QString("drag-") + (by.y() ? "up" : "along"));
        QTest::mouseRelease(ui.window, Qt::LeftButton, Qt::NoModifier, from + by);
        QTest::qWait(30);
        desk.idle(reason);
    };
    studio.selectClip(studio.visibleParts(0, 20).first().toMap()["id"].toString());
    const auto first = studio.selectedId();
    const auto step = ui.get("selectFirstClip")->width();
    drag({int(step * 1.2), 0}, "Swap with the next shot");
    check(studio.selectedId() == first && desk.at() == 144 && studio.duration() == 240,
          "Dragging over a neighbour trades places");
    studio.undo();
    desk.idle("Undo the swap");
    const auto lanes = ui.get("lanes")->mapToScene({0, 0}).y();
    drag({0, int(lanes) + 10 - ui.point("selectFirstClip").y()}, "Layer the shot");
    check(studio.selectedPart()["videoLane"] == 1 && desk.at() == 0, "Dragging up makes an overlay");
    studio.undo();
    desk.idle("Undo the layer");

    const auto middle = ui.point("lanes");
    const auto width = ui.get("selectFirstClip")->width();
    QTest::wheelEvent(ui.window, middle, {0, 120}, {}, Qt::ControlModifier);
    waitFor([&] { return ui.get("selectFirstClip")->width() > width * 1.1; }, "Zoom with the wheel");
    ui.click("fitButton");

    ui.window->setProperty("ripple", false);
    ui.click("selectFirstClip");
    desk.key(Qt::Key_Delete, {}, "Delete opens confirmation");
    ui.get("confirmDeleteYes");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("confirmDeleteYes"); }, "Escape cancels delete");
    check(studio.clipCount() == 2 && !ui.find("confirmDeleteYes"), "Escape cancels delete");
    desk.key(Qt::Key_Delete, {}, "Delete opens confirmation again");
    ui.get("confirmDeleteYes");
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return !studio.busy() && !ui.find("confirmDeleteYes") && studio.clipCount() == 1; },
            "Enter confirms delete");
    check(studio.clipCount() == 1 && studio.duration() == 240, "Ripple off leaves the gap");
    desk.key(Qt::Key_Delete, {}, "Delete again");
    check(studio.clipCount() == 1 && !ui.find("confirmDeleteYes"),
          "A second Delete has nothing selected");
    const auto from = ui.get("lanes")->mapToScene({60, 60}).toPoint();
    QTest::mouseClick(ui.window, Qt::RightButton, Qt::NoModifier, from);
    ui.click("closeGap");
    desk.idle("Close the gap");
    check(studio.duration() == 144, "Close a gap from its menu");
    // Multi-select with Ctrl+A and delete with Ctrl+Backspace + Enter.
    studio.undo();
    desk.idle("Restore gap");
    studio.undo();
    desk.idle("Restore both clips");
    QTest::keyClick(ui.window, Qt::Key_A, Qt::ControlModifier);
    waitFor([&] { return studio.selectedCount() == 2; }, "Command+A selects all clips");
    QTest::keyClick(ui.window, Qt::Key_Backspace, Qt::ControlModifier);
    ui.get("confirmDeleteYes");
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return !studio.busy() && !ui.find("confirmDeleteYes") && studio.clipCount() == 0; },
            "Command+Backspace + Return deletes all selected clips");
    studio.undo();
    desk.idle("Restore all clips after multi-delete");
    check(studio.clipCount() == 2, "Single undo restores all multi-deleted clips");
    ui.window->setProperty("ripple", true);
    desk.undoTo(2);
}
void rooms(Desk desk) {
    auto& [studio, ui] = desk;
    const auto revision = studio.revision();
    check(ui.get("undoButton")->isEnabled(), "Undo is ready in Edit");
    ui.click("roomStory");
    QTest::qWait(100);
    check(!ui.find("undoButton"), "Undo cannot change a cut that is not on screen");
    check(studio.revision() == revision, "The cut stays as it was");
    ui.click("roomEdit");
    waitFor([&] { return ui.find("undoButton") != nullptr; }, "Undo returns in Edit");
    // Search opens the bin even when it is already open.
    for (int i = 0; i < 2; ++i) {
        QTest::keyClick(ui.window, Qt::Key_K, Qt::ControlModifier);
        waitFor([&] { return ui.get("findTool")->hasActiveFocus(); }, "Search");
        for (char letter : std::string("project bin"))
            QTest::keyClick(ui.window, letter);
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTest::qWait(150);
        check(ui.window->property("desk").value<QQuickItem*>()->property("binShown").toBool(),
              "Finding the bin shows it");
    }
}
void shape(Desk desk) {
    auto& [studio, ui] = desk;
    ui.click("frameShape");
    ui.capture("frame-shape");
    desk.press("frame9x16", "Vertical frame");
    check(studio.frame()["label"] == "9:16", "Phone shape");
    desk.press("fitFrame", "Show it all");
    check(studio.frame()["fill"] == false, "Bars instead of a crop");
    desk.press("fillFrame", "Fill");
    ui.click("closeFrame");
    waitFor([&] { return studio.player()->picture().height() > studio.player()->picture().width(); },
            "The viewer shows the vertical picture");
    ui.capture("vertical");
}
void transcript(Desk desk, const QString& voice) {
    auto& [studio, ui] = desk;
    auto& words = *studio.dialogue();
    studio.reviewImport(QUrl::fromLocalFile(voice), false, 0);
    desk.idle("Review the voice");
    studio.acceptImport(true);
    desk.idle("Add the voice");
    ui.click("wordsTab");
    ui.capture("transcript-start");
    ui.click("transcribe");
    waitFor([&] { return !studio.busy() && words.needsLanguage(); }, "Ask before downloading");
    ui.capture("transcript-download");
    ui.click("downloadSpeech");
    waitFor([&] { return !studio.busy() && words.wordCount() == 6; }, "Words appear");
    ui.capture("transcript");
    const auto length = studio.duration();
    ui.click("word1");
    check(studio.player()->position() == words.frameOf(1), "A word moves the playhead");
    QTest::mouseClick(ui.window, Qt::LeftButton, Qt::ShiftModifier, ui.point("word2"));
    waitFor([&] { return ui.find("cutWords") != nullptr; }, "A phrase is chosen");
    ui.capture("transcript-phrase");
    desk.key(Qt::Key_Delete, {}, "Cut the phrase");
    waitFor([&] { return words.wordCount() == 4; }, "The words leave the transcript");
    check(studio.duration() < length && studio.clipCount() >= 2, "Delete cuts the words, not the clip");
    studio.undo();
    desk.idle("Undo the phrase");
    check(words.wordCount() == 6 && studio.duration() == length, "Undo restores the phrase");
    ui.click("word4");
    ui.click("fixWord");
    ui.get("correctedWord")->setProperty("text", "Shall we");
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return !studio.busy() && words.phrase(4, 4) == "Shall we"; }, "Correct a word");
    check(ui.window->property("clearKeys").toBool(), "Shortcuts work again once the word is fixed");
    desk.press("removeFillers", "Remove fillers");
    check(words.fillers() == 0 && words.wordCount() == 5, "No more um");
    ui.click("findPauses");
    waitFor([&] { return !studio.busy() && ui.find("removePauses"); }, "Pauses found");
    ui.capture("transcript-pauses");
    const auto before = studio.duration();
    desk.press("removePauses", "Remove pauses");
    check(studio.duration() < before, "The film is tighter");
    ui.click("captionsView");
    desk.press("showCaptions", "Captions on");
    check(studio.captions()["on"].toBool(), "Captions are part of the cut");
    desk.press("highlightWords", "Highlight words");
    desk.seek(words.frameOf(1) + 1);
    ui.capture("captions");
    ui.click("exportButton");
    ui.get("movieSize");
    ui.capture("export-size");
    ui.click("cancelMovie");
    waitFor([&] { return !ui.find("movieSize"); }, "Export closes");
}
void asking(Desk& desk) {
    auto& [studio, ui] = desk;
    desk.idle("Ready to ask");
    QTest::keyClick(ui.window, Qt::Key_J, Qt::ControlModifier);
    auto* request = ui.get("askText");
    ui.capture("ask");
    request->setProperty("text",
                         "Make clip 1 black and white, fade out over 1 second and paint the sky green");
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return !studio.busy() && ui.find("applyChange"); }, "Return shows the changes");
    const auto before = studio.revision();
    check(studio.film()->change()["steps"].toStringList().size() == 2 &&
              studio.film()->change()["skipped"].toStringList().size() == 1,
          "Two steps and one that cannot be done");
    ui.get("askSkipped");
    ui.capture("ask-review");
    desk.press("applyChange", "Apply the request");
    check(studio.revision() != before && !ui.find("applyChange"), "The request is part of the cut");
    ui.capture("ask-done");
}
void exercise(Studio& studio, Screen ui, const QString& voice) {
    ui.window->resize(1440, 900);
    waitFor([&] { return ui.window->isExposed(); }, "Edit window");
    ui.window->requestActivate();
    ui.click("trySample");
    waitFor([&] { return studio.ready() && !studio.busy(); }, "Sample");
    Desk desk{studio, ui};
    keyboard(desk);
    proShortcuts(desk);
    focusReturns(desk);
    pace(desk);
    pointer(desk);
    rooms(desk);
    shape(desk);
    transcript(desk, voice);
    asking(desk);
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("EditingWindow");
    return runTests([&] {
        QTemporaryDir t;
        const auto args = app.arguments();
        check(t.isValid() && QDir().mkpath(args.at(2)), "Test area");
        const auto voice = t.filePath("Voice.wav"), helper = t.filePath("listener");
        writeVoice(voice);
        writeListener(helper);
        Paths paths{args.at(1), t.path() + "/Projects", t.path() + "/Cache",
                    t.path() + "/preferences.ini"};
        paths.listener = helper;
        Studio studio(paths);
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load editor");
        exercise(studio, {window, args.at(2)}, voice);
    });
}

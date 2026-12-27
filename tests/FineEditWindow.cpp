#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace ui_test;
using namespace aureon::desktop;
namespace {
void finish(Studio& studio) {
    waitFor([&] { return !studio.busy(); }, "Finish timeline edit", making);
    check(studio.error().isEmpty(), studio.error().toStdString());
    QTest::qWait(80);
}
void sound(Studio& s) {
    const auto id = s.selectedId();
    const auto settings = s.selectedPart();
    s.volumeKey(40, .5);
    finish(s);
    const auto before = s.revision();
    auto sound = settings;
    sound["gain"] = .55;
    sound["pan"] = -.2;
    sound["low"] = 3.;
    sound["mid"] = -1.;
    sound["high"] = 2.5;
    sound["noise"] = true;
    sound["fadeIn"] = 4;
    sound["fadeOut"] = 7;
    s.applyClipSound(id, sound);
    finish(s);
    const auto after = s.selectedPart();
    check(s.revision() == before + 1 && after["gain"] == .55 && after["low"] == 3. &&
              after["noise"].toBool() && after["fadeOut"] == 7 &&
              after["volumeKeys"].toList().size() == 1,
          "Pasting saved sound settings preserves automation in a single edit");
    s.undo();
    finish(s);
    check(s.selectedPart()["gain"] == settings["gain"] && s.selectedPart()["low"] == settings["low"],
          "Undo the whole sound paste at once");
    s.undo();
    finish(s);
    s.toggleTrack(true, 0, "solo");
    finish(s);
    s.toggleTrack(true, 1, "solo");
    finish(s);
    const auto solos = s.revision();
    s.resetTracks(true, "solo");
    finish(s);
    check(s.revision() == solos + 1 && s.tracks().size() == 2, "Clear all solos with one revision");
    s.undo();
    finish(s);
    check(s.tracks().size() == 3 && s.tracks().last().toMap()["solo"].toBool(),
          "One undo restores the solos");
    s.undo();
    finish(s);
    s.undo();
    finish(s);
}
void quality(Studio& s, Screen ui) {
    const auto original = s.selectedId();
    auto fix = [&](const QString& label) {
        ui.click("exportButton");
        waitFor([&] { return !s.filmCheck().value("running", true).toBool(); }, "Finish QC", making);
        const auto findings = s.filmCheck()["findings"].toList();
        const auto found = std::find_if(findings.cbegin(), findings.cend(), [&](const auto& item) {
            return item.toMap()["fix"].toMap()["label"] == label;
        });
        check(found != findings.cend(), "Missing fix " + label.toStdString());
        const auto token = found->toMap()["fix"].toMap()["token"].toString();
        check(!token.isEmpty(), "Repair identifies the edit that passed the check");
        const auto rev = s.revision();
        ui.click("reviewFindings");
        ui.capture("check-" + label);
        const auto action = QByteArray("applyFinding") + QByteArray::number(found - findings.cbegin());
        ui.click(action.constData());
        finish(s);
        check(s.revision() == rev + 1, "Repair is a single edit");
        waitFor([&] { return !s.filmCheck().value("running", true).toBool(); },
                "Recheck the corrected film", making);
        for (const auto& item : s.filmCheck()["findings"].toList())
            check(item.toMap()["fix"].toMap()["label"] != label, "Issue cleared");
        ui.click("exportFromCheck");
        ui.click("cancelMovie");
        s.applyFinding(token);
        check(s.revision() == rev + 1 && !s.busy(), "Old check results cannot edit the new revision");
    };
    s.splitAt(96);
    finish(s);
    s.moveTo(102, 0, 0, s.revision());
    finish(s);
    check(s.duration() == 246, "Deliberate gap");
    fix("Close gap");
    check(s.duration() == 240, "Removed the six-frame gap");
    for (int i = 0; i < 3; ++i) {
        s.undo();
        finish(s);
    }
    // Undo removed the selected right half. Choose the original explicitly for the next edit.
    s.selectClip(original);
    const auto id = s.selectedSourceId();
    s.trim(0, 96, s.revision());
    finish(s);
    s.place(id, "append", 90, 72);
    finish(s);
    fix("Trim repeat");
    check(s.duration() == 162, "Trimmed only the repeated frames");
    for (int i = 0; i < 3; ++i) {
        s.undo();
        finish(s);
    }
    check(s.duration() == 240 && s.clipCount() == 1, "All original footage intact");
    s.selectClip(original);
}
void precision(Studio& s, Screen ui) {
    s.splitAt(72);
    finish(s);
    const auto middle = s.selectedId();
    s.splitAt(144);
    finish(s);
    s.selectClip(middle);
    const auto initial = s.revision();
    QSignalSpy frames(&s, &Studio::trimFramesReady);
    int latest = 0;
    for (int offset = 0; offset < 18; ++offset) {
        const auto tiles = s.precisionView("slip", offset)["stills"].toList();
        check(tiles.size() == 4 && tiles[1].toMap()["frame"] == 72 + offset,
              "Planning uses source-frame addresses, without decoding the images");
        latest = s.requestTrimFrames(tiles);
    }
    check(frames.isEmpty(), "Reading pictures leaves the trim controls responsive");
    waitFor([&] { return !frames.empty(); }, "Deliver the most recent pictures");
    const auto pictures = frames.first()[1].toList();
    check(frames.size() == 1 && frames.first()[0].toInt() == latest && pictures.size() == 4 &&
              pictures[1].value<QImage>() ==
                  s.preview(s.selectedSourceId())
                      ->frame(89)
                      .scaled(360, 210, Qt::KeepAspectRatio, Qt::SmoothTransformation),
          "An old slider request cannot replace the final trim frame");
    QTest::keyClick(ui.window, Qt::Key_T, Qt::ShiftModifier);
    ui.get("trimByFrames");
    ui.click("plusFive");
    waitFor([&] { return !ui.get("trimFrame1")->property("pending").toBool(); },
            "Show pictures for the current trim");
    ui.capture("slip");
    check(!ui.get("trimFrame1")->property("frame").value<QImage>().isNull() && s.revision() == initial,
          "Inspect new frames before editing the source");
    ui.click("applyPrecision");
    finish(s);
    check(s.first() == 77 && s.selectedPart()["at"] == 72 && s.duration() == 240,
          "Slip changes only the source");
    s.undo();
    finish(s);
    s.selectClip(middle);
    QTest::keyClick(ui.window, Qt::Key_T, Qt::ShiftModifier);
    ui.click("trim-slide");
    ui.click("minusFive");
    ui.click("applyPrecision");
    finish(s);
    check(s.first() == 72 && s.selectedPart()["at"] == 67 && s.duration() == 240,
          "Slide between two locked times");
    const auto preview = s.precisionView("out", 2);
    check(preview["issue"].toString().isEmpty() && preview["out"].toInt() == 141,
          "Inspect an outgoing roll");
    s.applyPrecision(middle, "out", 2, s.revision());
    finish(s);
    check(s.end() == 146 && s.duration() == 240, "Roll trades frames with the neighbor");
    s.applyPrecision(middle, "in", 1, s.revision() - 1);
    check(!s.error().isEmpty() && !s.busy(), "A stale plan cannot overwrite a later edit");
    s.clearError();
    s.applyDurationFit(middle, 100, true, s.revision() - 1);
    check(!s.error().isEmpty() && !s.busy() && s.duration() == 240,
          "A duration review belongs to one clip and revision");
    s.clearError();
}
void markers(Studio& s, Screen ui) {
    s.player()->seek(44);
    QTest::keyClick(ui.window, Qt::Key_M, Qt::ControlModifier | Qt::AltModifier);
    ui.get("markerName")->setProperty("text", "Crossing");
    ui.click("markerColor4");
    ui.click("saveMarker");
    finish(s);
    check(s.markerDetails().size() == 1 && s.markerDetails()[0].toMap()["frame"] == 44 &&
              s.markerDetails()[0].toMap()["name"] == "Crossing" &&
              s.markerDetails()[0].toMap()["color"] == 4,
          "Add an identified cue without a placeholder");
    s.markAt(110);
    finish(s);
    s.player()->seek(60);
    check(ui.find("cueLabel44") && ui.get("cueLabel44")->property("text") == "Crossing",
          "A named cue is readable on the ruler");
    ui.click("cueLabel44");
    check(s.player()->position() == 44, "Click a cue name to seek directly to its frame");
    s.player()->seek(60);
    QTest::keyClick(ui.window, Qt::Key_M, Qt::ControlModifier | Qt::AltModifier);
    ui.get("markerSearch")->setProperty("text", "cross");
    ui.click("cue44");
    check(s.player()->position() == 44, "Search and jump to a cue");
    ui.get("cueFrame")->setProperty("text", "51");
    ui.capture("cues");
    ui.click("saveMarker");
    finish(s);
    check(s.hasMarker(51) && !s.hasMarker(44) && s.hasMarker(110), "Move just one named cue");
}
void rhythm(Studio& s, Screen ui) {
    const auto cut = s.sequenceId();
    const auto base = s.revision();
    const auto id = s.selectedSourceId();
    QSignalSpy scan(&s, &Studio::rhythmFound);
    s.detectRhythm(0, 240);
    finish(s);
    check(scan.size() == 1 && scan.first().first().toMap().contains("accents") && s.revision() == base,
          "Analyze the actual mix without changing the cut");
    QTest::keyClick(ui.window, Qt::Key_B, Qt::ShiftModifier);
    ui.click("manualPulse");
    ui.get("pulseTempo")->setProperty("text", "120");
    ui.capture("rhythm");
    ui.click("applyRhythm");
    finish(s);
    check(s.markers().size() == 22 && s.hasMarker(12) && s.hasMarker(228) && s.hasMarker(51),
          "One revision adds beats and keeps the existing cues");
    s.undo();
    finish(s);
    check(s.markers().size() == 2 && s.markerDetails().first().toMap()["name"] == "Crossing",
          "Undo a group of beats");
    QVariantMap setup{{"first", 0},
                      {"end", 240},
                      {"tempo", 120},
                      {"every", 4},
                      {"offset", 0},
                      {"sequence", cut},
                      {"version", s.revision()},
                      {"action", "cover"},
                      {"files", QStringList{id}}};
    s.applyRhythm(setup);
    finish(s);
    check(s.sequenceId() != cut && s.clipCount() == 8 && s.duration() == 240 &&
              s.tracks().first().toMap()["label"] == "Rhythm",
          "Picture montage creates a separate cut and keeps the original clips");
    s.switchCut(cut);
    finish(s);
    check(s.clipCount() == 3 && s.markers().size() == 2, "Original cut does not change");
    setup["version"] = base;
    s.applyRhythm(setup);
    check(!s.error().isEmpty() && !s.busy(), "Recheck the revision before editing");
    s.clearError();
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("FineEdit");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args[2]), "Test area");
        Studio studio(
            {args[1], temp.filePath("Projects"), temp.filePath("Cache"), temp.filePath("prefs.ini")});
        QQmlApplicationEngine engine;
        Screen ui{openWindow(engine, studio), args[2]};
        check(ui.window, "Load editor");
        ui.window->resize(1240, 800);
        waitFor([&] { return ui.window->isExposed(); }, "Ready");
        ui.click("trySample");
        finish(studio);
        sound(studio);
        quality(studio, ui);
        precision(studio, ui);
        markers(studio, ui);
        rhythm(studio, ui);
    });
}

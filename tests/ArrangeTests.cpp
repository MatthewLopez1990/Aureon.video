// The everyday actions of a cut, driven the way the interface drives them.
#include "Checks.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QImage>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon::desktop;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 12000), "Project operation timed out");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
QVariantMap part(const Studio& editor, const QString& id) {
    for (const auto& row : editor.visibleParts(0, 100000))
        if (row.toMap()["id"] == id && !row.toMap()["audio"].toBool())
            return row.toMap();
    return {};
}
QStringList order(const Studio& editor) {
    QMap<int, QString> clips;
    for (const auto& row : editor.visibleParts(0, 100000))
        if (!row.toMap()["audio"].toBool())
            clips[row.toMap()["at"].toInt()] = row.toMap()["id"].toString();
    return clips.values();
}
void selection(Studio& editor) {
    for (int at : {60, 120, 180}) {
        editor.select(false);
        editor.player()->seek(at);
        check(editor.canSplit(), "The clip under the playhead can be split without selecting it");
        editor.splitAt(at);
        wait(editor);
    }
    const auto clips = order(editor);
    check(clips.size() == 4, "Four clips");
    editor.selectClip(clips[2]);
    editor.removeSelected(true);
    wait(editor);
    check(editor.clipCount() == 3 && !editor.selected(), "Nothing is selected after a delete");
    editor.removeSelected(true);
    check(!editor.busy() && editor.clipCount() == 3, "A second Delete leaves the film alone");
    editor.toggleTrack(true, 0, "mute");
    wait(editor);
    check(!editor.selected(), "Muting a track does not select a clip");
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 4, "Undo brings the clip back");
}
void playsThrough(Studio& editor) {
    editor.player()->setMuted(true);
    editor.player()->seek(0);
    editor.player()->toggle();
    check(QTest::qWaitFor([&] { return editor.player()->position() > 6; }, 5000), "Playing");
    editor.markAt(editor.player()->position());
    wait(editor);
    editor.toggleTrack(true, 0, "solo");
    wait(editor);
    check(editor.player()->playing() && editor.markers().size() == 1,
          "Markers and track buttons never stop playback");
    editor.player()->pause();
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
}
void arranging(Studio& editor) {
    auto clips = order(editor);
    editor.rearrange(clips[0], 40, editor.revision());
    wait(editor);
    check(order(editor) == QStringList{clips[1], clips[0], clips[2], clips[3]} &&
              editor.selectedId() == clips[0] && editor.duration() == 240,
          "Dragging past a neighbour reorders the cut");
    editor.undo();
    wait(editor);

    editor.selectClip(clips[1]);
    editor.setSpeed(200);
    wait(editor);
    check(editor.selectedPart()["speed"] == 200 && editor.duration() == 210 && editor.total() == 120,
          "Double speed takes half the time");
    editor.setDissolve(12);
    wait(editor);
    check(editor.selectedPart()["dissolve"] == 12 && editor.selectedPart()["joined"].toBool(),
          "Dissolve from the clip before");
    editor.selectClip(clips[0]);
    editor.setDissolve(12);
    wait(editor);
    check(editor.error().isEmpty() && editor.selectedPart()["joinedAfter"].toBool(),
          "The first clip targets the seam with the following clip");

    editor.selectClip(clips[1]);
    editor.copySelected();
    editor.duplicateSelected();
    wait(editor);
    check(editor.clipCount() == 5 && editor.duration() == 240 && editor.selectedPart()["at"] == 90 &&
              editor.selectedPart()["speed"] == 200,
          "A duplicate follows its original with every setting");
    editor.player()->seek(0);
    editor.paste();
    wait(editor);
    check(editor.clipCount() == 6 && editor.selectedPart()["at"] == 0 && editor.duration() == 270,
          "Paste inserts at the playhead");
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 4 && editor.duration() == 210, "Each action is one undo step");

    editor.selectClip(clips[1]);
    editor.setLook(.6, 1.2, .3, 1, 0, 0, 0, 0);
    wait(editor);
    editor.copySelected();
    editor.pasteGrade(true);
    wait(editor);
    editor.selectClip(clips[3]);
    check(editor.selectedPart()["exposure"].toDouble() == .6 && editor.selectedPart()["speed"] == 100,
          "Color matches everywhere and nothing else changes");
}
void dragging(Studio& editor) {
    const auto clips = order(editor);
    editor.selectClip(clips[0]);
    editor.dropClip(40, 0, 0, editor.revision());
    wait(editor);
    check(order(editor)[1] == clips[0], "A drop onto the next clip swaps them");
    editor.undo();
    wait(editor);
    editor.selectClip(clips[0]);
    QString said;
    const auto listening =
        QObject::connect(&editor, &Studio::notice, [&](const QString& text) { said = text; });
    editor.dropClip(5, 0, 0, editor.revision());
    wait(editor);
    QObject::disconnect(listening);
    check(order(editor) == clips && !said.isEmpty(), "A short nudge into a neighbour explains itself");
    editor.dropClip(20, 1, 0, editor.revision());
    wait(editor);
    check(editor.selectedPart()["videoLane"] == 1 && editor.selectedPart()["at"] == 20 &&
              editor.selectedPart()["audioLane"] != 0,
          "Dragging up makes an overlay and finds room for its sound");
    editor.undo();
    wait(editor);
}
void placing(Studio& editor) {
    const auto source = editor.library().first().toMap()["id"].toString();
    const auto clips = editor.clipCount();
    // Free sound already plays on A1 where the new clip goes.
    editor.selectClip(order(editor)[0]);
    editor.separateSound();
    wait(editor);
    for (const char* mode : {"insert", "overwrite"}) {
        editor.player()->seek(6);
        editor.place(source, mode, 0, 24);
        wait(editor);
        check(editor.selectedPart()["at"] == 6 && editor.selectedPart()["frames"] == 24 &&
                  !!editor.selectedPart()["sound"].toBool(),
              std::string("Placing over free sound uses another track: ") + mode);
        editor.undo();
        wait(editor);
    }
    editor.undo();
    wait(editor);
    check(editor.clipCount() == clips, "Back to the first arrangement");
}
void emptied(Studio& editor, const QString& movie, const QTemporaryDir& temp) {
    const auto fast = temp.path() + "/Sixty.mov";
    check(QProcess::execute(FFMPEG_PATH,
                            {"-v", "error", "-i", movie, "-t", "2", "-an", "-vf", "fps=60,scale=640:360",
                             "-c:v", "libx264", "-preset", "ultrafast", fast}) == 0,
          "Stage a 60 fps clip");
    editor.trySample();
    wait(editor);
    editor.reviewImport(QUrl::fromLocalFile(fast));
    wait(editor);
    editor.acceptImport(true);
    wait(editor);
    const auto source = editor.selectedPart()["source"].toString();
    while (editor.clipCount()) {
        editor.selectClip(order(editor)[0]);
        editor.removeClip();
        wait(editor);
    }
    editor.place(source, "append");
    wait(editor);
    check(editor.clipCount() == 1 && editor.duration() == 48,
          "A faster clip fits an emptied timeline: " + std::to_string(editor.duration()));
}
void importing(Studio& editor, const QString& movie, const QTemporaryDir& temp) {
    const auto clips = editor.clipCount();
    const auto notes = temp.path() + "/notes.txt", second = temp.path() + "/Second.mov";
    QFile file(notes);
    check(file.open(QIODevice::WriteOnly) && file.write("hello") == 5 && QFile::copy(movie, second),
          "Stage files");
    file.close();
    QString said;
    const auto listening =
        QObject::connect(&editor, &Studio::notice, [&](const QString& text) { said = text; });
    editor.dropAll(
        {QUrl::fromLocalFile(movie), QUrl::fromLocalFile(notes), QUrl::fromLocalFile(second)});
    wait(editor);
    check(editor.importReady() && editor.importSummary().contains("2 more files will follow"),
          editor.importSummary().toStdString());
    editor.acceptImport(true);
    wait(editor);
    QObject::disconnect(listening);
    check(editor.clipCount() == clips + 2 && said.contains("notes.txt"), said.toStdString());
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
    check(editor.clipCount() == clips, "Each import can be undone");
}
void edges(Studio& editor) {
    const auto clips = order(editor);
    editor.select(false);
    const int start = part(editor, clips[2])["at"].toInt();
    editor.player()->seek(start + 10);
    editor.trimToPlayhead(true, true);
    wait(editor);
    check(part(editor, clips[2])["at"].toInt() == start && editor.duration() == 200 &&
              editor.player()->position() == start,
          "Cut the head at the playhead and close up");
    editor.player()->seek(start + 20);
    editor.trimToPlayhead(false, false);
    wait(editor);
    check(editor.duration() == 200 &&
              part(editor, clips[2])["end"].toInt() - part(editor, clips[2])["first"].toInt() == 20,
          "Without ripple the rest of the film stays in place");
    editor.player()->seek(start + 25);
    editor.closeGap(start + 25);
    wait(editor);
    check(editor.duration() == 170 && part(editor, clips[3])["at"].toInt() == start + 20,
          "Close the gap");
    editor.closeGap(start + 5);
    check(editor.error().contains("empty space"), "No gap here");
    editor.clearError();
    editor.player()->seek(0);
    editor.seekCut(1);
    check(editor.player()->position() == 60, "Next cut");
    editor.seekCut(1);
    editor.seekCut(-1);
    check(editor.player()->position() == 60, "Previous cut");
}
void multiSelectAndBatch(Studio& editor) {
    const auto clips = order(editor);
    check(clips.size() == 4, "Four clips ready for multi-select");
    const int beforeDur = editor.duration();
    const int c1Len = part(editor, clips[1])["end"].toInt() - part(editor, clips[1])["first"].toInt();
    const int c2Len = part(editor, clips[2])["end"].toInt() - part(editor, clips[2])["first"].toInt();
    const int c0Len = part(editor, clips[0])["end"].toInt() - part(editor, clips[0])["first"].toInt();
    const int c2At = part(editor, clips[2])["at"].toInt();
    const int c3At = part(editor, clips[3])["at"].toInt();
    editor.selectAllClips();
    check(editor.selectedCount() == 4 && editor.selectedIds().size() == 4 && editor.canRemoveSelected(),
          "selectAllClips selects every clip");
    editor.toggleClipSelection(clips[1]);
    check(editor.selectedCount() == 3 && !editor.selectedIds().contains(clips[1]),
          "toggleClipSelection removes a clip from selection");
    editor.toggleClipSelection(clips[1]);
    check(editor.selectedCount() == 4 && editor.selectedIds().contains(clips[1]),
          "toggleClipSelection adds a clip back");
    editor.selectClip(clips[0]);
    editor.selectRangeTo(clips[2]);
    check(editor.selectedCount() == 3 && editor.selectedIds().contains(clips[0]) &&
              editor.selectedIds().contains(clips[1]) && editor.selectedIds().contains(clips[2]),
          "selectRangeTo selects contiguous clip range");

    // Multi-clip ripple delete + single undo.
    editor.selectClip(clips[1]);
    editor.toggleClipSelection(clips[2]);
    editor.removeSelected(true);
    wait(editor);
    check(editor.clipCount() == 2 && !editor.selected() &&
              editor.duration() == beforeDur - c1Len - c2Len,
          "Multi-clip ripple remove deletes both clips in one edit");
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 4 && editor.duration() == beforeDur, "Single undo restores both clips");

    // Multi-clip gap delete + single undo.
    editor.selectClip(clips[1]);
    editor.toggleClipSelection(clips[2]);
    editor.removeSelected(false);
    wait(editor);
    check(editor.clipCount() == 2 && editor.duration() == beforeDur,
          "Multi-clip non-ripple remove leaves gap");
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 4, "Undo restores gap-deleted clips");

    // Multi-clip copy/paste & duplicate.
    editor.selectClip(clips[0]);
    editor.toggleClipSelection(clips[1]);
    editor.copySelected();
    editor.player()->seek(0);
    editor.paste();
    wait(editor);
    check(editor.clipCount() == 6 && editor.duration() == beforeDur + c0Len + c1Len,
          "Multi-clip copy/paste inserts both");
    editor.undo();
    wait(editor);
    editor.selectClip(clips[0]);
    editor.toggleClipSelection(clips[1]);
    editor.duplicateSelected();
    wait(editor);
    check(editor.clipCount() == 6 && editor.duration() == beforeDur + c0Len + c1Len,
          "Multi-clip duplicate inserts both");
    editor.undo();
    wait(editor);

    // Multi-clip nudge & track move.
    editor.selectClip(clips[2]);
    editor.toggleClipSelection(clips[3]);
    editor.nudgeSelected(12);
    wait(editor);
    check(part(editor, clips[2])["at"].toInt() == c2At + 12 &&
              part(editor, clips[3])["at"].toInt() == c3At + 12,
          "nudgeSelected shifts selected clips together");
    editor.nudgeSelected(-6);
    wait(editor);
    check(part(editor, clips[2])["at"].toInt() == c2At + 6, "nudgeSelected shifts left");
    editor.moveSelectedTrack(1);
    wait(editor);
    check(part(editor, clips[2])["lane"].toInt() == 1 && part(editor, clips[3])["lane"].toInt() == 1,
          "moveSelectedTrack moves selected clips to V2");
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);

    // Two-clip linkSelected links detached picture + audio.
    editor.selectClip(clips[0]);
    editor.separateSound();
    wait(editor);
    const auto audioId = editor.selectedId();
    editor.selectClip(clips[0]);
    editor.toggleClipSelection(audioId);
    editor.linkSelected();
    wait(editor);
    check(editor.selectedPart()["picture"].toBool() && editor.selectedPart()["sound"].toBool(),
          "Two-clip linkSelected re-links video and audio");
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);

    // splitClipAt splits target clip at requested frame.
    editor.splitClipAt(clips[0], 30);
    wait(editor);
    check(editor.clipCount() == 5, "splitClipAt splits clip directly");
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 4, "Undo restores splitClipAt");
}
void finish(Studio& editor, const QTemporaryDir& temp) {
    editor.setFrame(9, 16, true);
    wait(editor);
    const auto sizes = editor.exportSizes();
    check(sizes.size() == 2 && sizes[0].toMap()["side"] == 0 && sizes[1].toMap()["side"] == 480 &&
              sizes[1].toMap()["label"].toString().contains("480 × 854"),
          sizes.last().toMap()["label"].toString().toStdString());
    check(editor.frame()["label"] == "9:16" && editor.format().startsWith("720 × 1280"),
          editor.format().toStdString());
    editor.setCaptions(
        {{"on", true}, {"place", 1}, {"size", 120}, {"boxed", false}, {"highlight", true}});
    wait(editor);
    check(editor.captions()["on"].toBool() && editor.captions()["size"] == 120, "Caption style");
    editor.setDuck(1, .7);
    wait(editor);
    check(editor.tracks().last().toMap()["duck"].toDouble() == .7, "Music ducks under speech");
    editor.toggleTrack(true, 1, "mute");
    wait(editor);
    check(editor.tracks().last().toMap()["duck"].toDouble() == .7, "Track buttons keep ducking");
    editor.player()->seek(30);
    check(QTest::qWaitFor([&] { return editor.player()->presented() == 30; }, 5000), "Picture");
    const auto still = temp.path() + "/still.png";
    editor.saveFrame(QUrl::fromLocalFile(still));
    const QImage saved(still);
    check(!saved.isNull() && saved.height() > saved.width(), "The saved picture has the new shape");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        QTemporaryDir temp;
        Studio editor({app.arguments().at(1), temp.path() + "/Films", temp.path() + "/cache",
                       temp.path() + "/local.ini"});
        editor.trySample();
        wait(editor);
        selection(editor);
        playsThrough(editor);
        arranging(editor);
        dragging(editor);
        placing(editor);
        importing(editor, app.arguments().at(1), temp);
        edges(editor);
        multiSelectAndBatch(editor);
        finish(editor, temp);
        editor.closeProject();
        wait(editor);
        check(!editor.canPaste(), "Copies belong to one project");
        emptied(editor, app.arguments().at(1), temp);
    });
}

#include "Checks.hpp"
#include "storage/Project.hpp"
#include "storage/Schema.hpp"
#include "storage/Sqlite.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
using namespace aureon;
namespace {
MediaFile file(const Id& id) {
    return {Source{id, Rate(), 240, true},
            std::string(64, 'a'),
            id + ".mov",
            "/test/" + id + ".mov",
            Origin::Link,
            1280,
            720,
            "{}"};
}
void revisions(QString folder) {
    auto project = Project::create(folder, "First assembly");
    auto original = project->read();
    auto one = file("one"), two = file("two");
    const auto group = Edits{
        Place{clipFrom("a", one.source, {0, 96})},       Place{clipFrom("b", two.source, {12, 132}, 96)},
        Place{clipFrom("c", one.source, {12, 84}, 216)}, SoundRange{"b", Part{{0, 144}, 84, 1}},
        TrackMix{1, Track{false, false, true, .8, .3}},  Marker{240, true}};
    auto cmd = original.command(group);
    cmd.incoming = {one, two};
    auto multi = project->dispatch(cmd);
    check(multi.sequence.length() == 288 && multi.library.size() == 2,
          "Three edits, two immutable files");
    auto look = Look{};
    look.warmth = .55;
    look.contrast = 1.3;
    look.fadeIn = 5;
    look.tones = {.45, -.3, .2, .15, -.2};
    look.motion = {{0, .2, .4, .8, 0}, {119, .7, .5, 1.2, 1}};
    auto edited = project->dispatch(
        multi.command(Edits{AdjustLook{"b", look}, AdjustSound{"b", Mix{.8, -.4, 5, 8}}}));
    // Every newer setting survives a save and reopen, and undo restores the exact earlier cut.
    auto styled = project->dispatch(
        edited.command(Edits{Retime{"c", 150}, Dissolve{"b", 7}, SetFrame{{9, 16, false}},
                             SetCaptions{{true, CaptionPlace::Top, 120, false, true}},
                             TrackMix{2, Track{false, false, false, .9, 0, .6}}}));
    const auto expected = styled.sequence;
    project.reset();
    project = Project::open(folder);
    check(project->read().sequence == expected && expected.get("c").speed == 150 &&
              expected.get("b").dissolve == 7 && expected.frame == Frame{9, 16, false} &&
              expected.captions.highlight && expected.audio[2].duck == .6,
          "New cut settings reopen exactly");
    edited = project->dispatch(styled.command(Undo{}));
    check(edited.sequence.clips == project->read().sequence.clips && !edited.sequence.captions.on &&
              edited.sequence.frame == Frame{} && edited.sequence.get("b").dissolve == 0,
          "Undo removes the new settings");
    const auto from = edited.sequence;
    auto draft =
        project->dispatch(edited.command(Draft{"draft", "First rough cut", Edits{Trim{"a", {0, 72}}}}));
    check(draft.sequence.id == "draft" && draft.sequence.length() == 264 && draft.sequences.size() == 2,
          "Draft preserves source cut");
    project.reset();
    project = Project::open(folder);
    auto active = project->read();
    check(active.sequence == draft.sequence, "Whole graph reopened");
    auto previous = project->dispatch(active.command(Undo{}));
    check(previous.sequence.length() == 288 && previous.sequence.id == "draft",
          "Draft inverse independent");
    auto main = project->switchSequence(from.id);
    check(main.sequence == from && main.sequence.get("b").look == look &&
              main.sequence.get("b").sound->at == 84,
          "Original untouched");
    auto undone = project->dispatch(main.command(Undo{}));
    check(undone.sequence.clips == multi.sequence.clips && undone.sequence.audio == multi.sequence.audio,
          "Undo group in original");
    auto current = project->switchSequence("draft");
    check(current.canRedo, "Switching sequences preserves redo");
    rejects([&] { project->dispatch(undone.command(Redo{})); }, "sequence");
    auto data = project->document("story");
    check(data.version == 0, "Document starts empty");
    project->put({{"story", 0, "hello"}, {"shots", 0, "[]"}});
    rejects([&] { project->put({{"shots", 1, "stale"}, {"story", 0, "oops"}}); }, "changed");
    check(project->document("shots").body == "[]" && project->read().sequence == current.sequence,
          "Unrelated changes preserve cut revision and rollback as a group");
    auto stored = project->registerFile(file("three"));
    check(stored.library.size() == 3 && stored.sequence == current.sequence,
          "Keeping media never inserts it");
    // Persist cross-source linked sound, independent soundSpeed, and Mix::crossfade.
    auto micFile = file("mic");
    micFile.source.audioOnly = true;
    micFile.width = micFile.height = 0;
    auto withMicCmd = stored.command(Edits{Place{clipFrom("m", micFile.source, {0, 72}, 0, -1, 3)}});
    withMicCmd.incoming = {micFile};
    auto withMic = project->dispatch(withMicCmd);
    auto detached = project->dispatch(
        withMic.command(Edits{SeparateAudio{"a", "old_a_snd"}, Remove{"old_a_snd", false},
                              Retime{"m", 150, false}, LinkClips{"a", "m"}}));
    Mix xfMix = detached.sequence.get("a").mix;
    xfMix.crossfade = 9;
    auto crossSaved = project->dispatch(detached.command(Edits{AdjustSound{"a", xfMix}}));
    const auto crossExpected = crossSaved.sequence;
    project.reset();
    project = Project::open(folder);
    const auto reopenedCross = project->read().sequence;
    check(reopenedCross == crossExpected && reopenedCross.get("a").soundSource.has_value() &&
              *reopenedCross.get("a").soundSource == micFile.source &&
              reopenedCross.get("a").soundSpeed == 150 &&
              reopenedCross.get("a").mix.crossfade == 9,
          "Cross-source link, soundSpeed, and audio crossfade survive save and reopen");
    auto undoneCross = project->dispatch(project->read().command(Undo{}));
    check(undoneCross.sequence.get("a").mix.crossfade == 0, "Undo clears crossfade");
    auto redoneCross = project->dispatch(undoneCross.command(Redo{}));
    check(redoneCross.sequence.clips == crossExpected.clips,
          "Redo restores crossfade and cross-source link");
}
void trackHistory(const QString& folder) {
    auto project = Project::create(folder, "Studio layout");
    auto view = project->read();
    auto original = file("rush");
    const auto legacy = project->dispatch(view.command(Edits{Insert{"c", original.source}}, original));
    const auto added = project->dispatch(legacy.command(
        Edits{AddTrack{Lane::Video}, AddTrack{Lane::Audio}, LabelTrack{Lane::Audio, 1, "Café · SFX", 6},
              Marker{0, true}, Marker{49, true}, NoteMarker{49, {"New morning", 3}}}));
    project.reset();
    project = Project::open(folder);
    check(project->read().sequence == added.sequence && added.sequence.audio[1].name == "Café · SFX" &&
              added.sequence.video[1].keep && added.sequence.markerNotes.at(49).name == "New morning" &&
              added.sequence.markerNotes.at(49).color == 3,
          "Tracks and named markers survive relaunch");
    const auto many =
        project->dispatch(added.command(Edits{Move{"c", 0, videoTracks - 1, audioTracks - 1}}));
    project->save();
    project.reset();
    project = Project::open(folder);
    check(project->read().sequence == many.sequence, "High tracks reopen with clip links");
    auto prior = project->dispatch(many.command(Undo{}));
    check(prior.sequence.trackCount(Lane::Video) == 2 && prior.sequence.audio[1].color == 6,
          "Undo restores empty track information");
    auto first = project->dispatch(prior.command(Undo{}));
    check(first.sequence.trackCount(Lane::Audio) == 1 && first.sequence.clips == legacy.sequence.clips,
          "Undo across old track representation");
    auto restored = project->dispatch(first.command(Redo{}));
    check(restored.sequence.audio == added.sequence.audio &&
              restored.sequence.video == added.sequence.video,
          "Redo reopens extended tracks");
    auto draft = project->dispatch(restored.command(Draft{"copy", "Alternate", {}}));
    check(draft.sequence.audio == added.sequence.audio, "Copy carries track names and colors");
}

void timebase(const QString& folder) {
    auto project = Project::create(folder, "Layered");
    auto empty = project->dispatch(project->read().command(Edits{AddTrack{Lane::Video}}));
    auto file30 = file("take");
    file30.source.rate = Rate(30);
    const auto movie = project->dispatch(
        empty.command(Edits{Place{clipFrom("take", file30.source, {0, 240}, 0, 1)}}, file30));
    check(movie.sequence.rate == Rate(30), "First placement sets the timebase after a track edit");
    project->dispatch(movie.command(Edits{Remove{"take"}}));
    project.reset();
    project = Project::open(folder);
    auto file24 = file("second");
    auto restored = project->dispatch(
        project->read().command(Edits{Place{clipFrom("set", file24.source, {0, 120})}}, file24));
    check(restored.sequence.rate == Rate(30),
          "Empty timeline retains a previously chosen timebase on disk");
    // Importing into the emptied cut keeps the titles and cues that are still on it in place.
    auto cleared = project->dispatch(restored.command(Edits{Marker{60, true}, Remove{"set"}}));
    const auto imported = project->dispatch(cleared.command(Edits{Insert{"again", file24.source}}));
    check(imported.sequence.rate == Rate(30) && imported.sequence.markers == cleared.sequence.markers &&
              imported.sequence.get("again").picture->range.size() == file24.source.available(Rate(30)),
          "Importing into an emptied cut keeps its timebase");
    restored = project->dispatch(imported.command(Undo{}));
    restored = project->dispatch(restored.command(Undo{}));
    const auto combined = project->dispatch(restored.command(Edits{
        Place{clipFrom("other", file30.source, {0, 120}, 0, 1, -1)}, ShiftTrack{Lane::Video, 1, 0}}));
    project.reset();
    project = Project::open(folder);
    check(project->read().sequence == combined.sequence &&
              combined.sequence.canvasSource() == file24.source.id,
          "The original canvas source survives reopening a reordered stack");
}
void upgrade(const QString& folder) {
    const auto path = folder + "/project.sqlite";
    check(QDir().mkdir(folder), "Migration folder");
    const auto id = QString::fromStdString(newId());
    QFile manifest(folder + "/manifest.json");
    check(manifest.open(QIODevice::WriteOnly), "Manifest");
    manifest.write(QString("{\"schema\":1,\"project\":\"%1\"}").arg(id).toUtf8());
    manifest.close();
    {
        aureon::sql::Database old(QFileInfo(folder).canonicalFilePath() + "/project.sqlite",
                                  SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE);
        old.exec(sql::schema);
        sql::Statement meta(old, "INSERT INTO project VALUES(1,?,'Old film','old')");
        meta.bind(1, id.toStdString());
        meta.run();
        old.exec("INSERT INTO media "
                 "VALUES('a','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa','Old."
                 "mov','/old.mov',0,1280,720,24,1,240,1,'{}');"
                 "INSERT INTO states(id,parent,clip,source,first_frame,last_frame) "
                 "VALUES(2,1,'take','a',0,192);"
                 "INSERT INTO history VALUES(1,'op',0,'edit',1,2)");
    }
    auto upgraded = Project::open(folder);
    const auto first = upgraded->read();
    check(QFile::exists(folder + "/project.v1.sqlite") && first.sequence.length() == 192,
          "Backup before legacy upgrade");
    auto next = upgraded->dispatch(first.command(Edits{Split{"take", 48, "after"}}));
    check(next.sequence.clips.size() == 2 && next.sequence.length() == 192, "Edit the converted cut");
    auto restore = upgraded->dispatch(next.command(Undo{}));
    check(restore.sequence.clips == first.sequence.clips && restore.canUndo,
          "Undo over the version boundary");
    rejects([&] { upgraded->dispatch(first.command(Undo{})); }, "revision");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        QTemporaryDir d;
        check(d.isValid(), "Temporary area");
        revisions(d.path() + "/new.aureon");
        trackHistory(d.path() + "/layout.aureon");
        timebase(d.path() + "/clock.aureon");
        upgrade(d.path() + "/old.aureon");
    });
}

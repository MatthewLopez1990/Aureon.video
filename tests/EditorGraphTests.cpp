#include "Checks.hpp"
#include "apps/desktop/Studio.hpp"
#include "media/Codec.hpp"
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <cmath>
using namespace aureon::desktop;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 60000), "Project operation timed out");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void drive(QString movie) {
    QTemporaryDir temp;
    Studio editor({movie, temp.path() + "/Films", temp.path() + "/cache", temp.path() + "/local.ini"});
    editor.trySample();
    wait(editor);
    auto root = editor.folder();
    editor.dip(24, 72, 6, .25);
    wait(editor);
    check(editor.selectedPart()["volumeKeys"].toList().size() == 4, "Four point dialogue dip");
    editor.undo();
    wait(editor);
    editor.player()->seek(10);
    editor.graphics()->add("title", {"Across cuts"});
    wait(editor);
    const auto across = editor.graphics()->selectedId();
    editor.graphics()->place(across, 10, 124, 0);
    wait(editor);
    editor.graphics()->position(across, .5, .95, 1); // Too low for the title-safe area.
    wait(editor);
    editor.selectClip(editor.visibleParts(0, 1).first().toMap()["id"].toString());
    const auto mediaId = editor.selectedSourceId();
    editor.catalogue(mediaId, "A", "Interview");
    wait(editor);
    check(editor.library().first().toMap()["bin"] == "A", "Media bin saved");
    check(editor.clipCount() == 1 && editor.library().size() == 1, "Initial one-clip path");
    auto first = editor.selectedId();
    editor.player()->seek(72);
    editor.splitAt(72);
    wait(editor);
    check(editor.clipCount() == 2 && editor.selectedId() != first && editor.duration() == 240 &&
              editor.selectedPart()["at"].toInt() == 72,
          "Playhead split selects right part");
    editor.trim(72, 192, editor.revision());
    wait(editor);
    check(editor.duration() == 192 && editor.first() == 72 && editor.end() == 192, "Trim right part");
    auto right = editor.selectedId();
    editor.setSoundRange(60, 204, 60, 1);
    wait(editor);
    check(editor.duration() == 204 && editor.selectedPart()["soundAt"].toInt() == 60,
          "Edit audio edges without moving picture");
    editor.setTrack(1, false, true, .6, .15);
    wait(editor);
    editor.volumeKey(12, .35);
    wait(editor);
    editor.equalize(2, -3, 1);
    wait(editor);
    editor.setSound(.5, -.25, 4, 10);
    wait(editor);
    editor.setLook(.5, 1.2, .3, 1.2, .1, 0, 0, 0);
    wait(editor);
    editor.setKey(0, .5, .5, 1, 1);
    wait(editor);
    editor.setKey(24, .5, .55, 1.3, .5);
    wait(editor);
    check(editor.selectedPart()["keys"].toList().size() == 2, "Two transform keyframes");
    auto colors = editor.selectedPart();
    check(colors["volumeKeys"].toList().first().toMap()["gain"].toDouble() == .35 &&
              colors["mid"].toDouble() == -3,
          "Mix effects survive ordinary control edits");
    colors["shadows"] = .5;
    colors["tint"] = -.3;
    colors["blacks"] = .1;
    colors["whites"] = -.25;
    colors["highlights"] = .2;
    const auto before = editor.revision();
    editor.setGrade(first, colors);
    check(!editor.busy() && editor.revision() == before && !editor.error().isEmpty(),
          "Reject a stale color selection");
    editor.clearError();
    editor.setGrade(right, colors);
    wait(editor);
    check(editor.revision() == before + 1 && editor.selectedPart()["shadows"].toDouble() == .5 &&
              editor.selectedPart()["keys"].toList().size() == 2,
          "One color operation preserves motion");
    editor.undo();
    wait(editor);
    check(editor.selectedPart()["shadows"].toDouble() == 0, "Undo advanced color");
    editor.redo();
    wait(editor);
    editor.setLook(.5, 1.2, .3, 1.2, .1, 1, 2, 1);
    wait(editor);
    check(editor.selectedPart()["tint"].toDouble() == -.3 && editor.selectedPart()["blend"] == 1,
          "Compositing edits preserve tone settings");
    editor.player()->seek(88); // The first frame of the clip fades up from black.
    check(QTest::qWaitFor([&] { return editor.player()->presented() == 88; }, 3000),
          "Preview for RGB scopes");
    check(editor.histogram(1).size() == 64 && editor.histogram(2).size() == 64 &&
              editor.histogram(3).size() == 64 && editor.histogram(1) != editor.histogram(3) &&
              editor.histogram(-1).isEmpty(),
          "RGB and luminance channels");
    editor.markAt(71);
    wait(editor);
    check(editor.snap(70, 2, right) == 72 || editor.snap(70, 2, right) == 71, "Snap to nearby guide");
    editor.separateSound();
    wait(editor);
    check(editor.clipCount() == 3 && !editor.selectedPart()["picture"].toBool(),
          "Separated sound becomes selectable");
    const auto audioId = editor.selectedId();
    editor.moveTo(72, -1, 2, editor.revision());
    wait(editor);
    editor.selectClip(right);
    editor.removeSelected(true);
    wait(editor);
    check(editor.clipCount() == 2, "Remove linked group");
    editor.undo();
    wait(editor);
    check(editor.clipCount() == 3, "One-step history");
    editor.reviewImport(QUrl::fromLocalFile(movie));
    wait(editor);
    editor.acceptImport(true);
    wait(editor);
    check(editor.library().size() == 2 && editor.clipCount() == 4, "Append another movie");
    auto duration = editor.duration();
    editor.duplicateSequence("My alternate");
    wait(editor);
    check(editor.sequenceList().size() == 2, "Alternate cut");
    const auto path = editor.library().first().toMap()["id"].toString();
    editor.player()->seek(0);
    editor.place(path, "overwrite", 0, 24);
    wait(editor);
    check(editor.duration() == duration, "Bounded overwrite");
    editor.switchCut(editor.sequenceList().first().toMap()["id"].toString());
    wait(editor);
    check(editor.clipCount() == 4, "Return to original");
    editor.closeProject();
    wait(editor);
    editor.openProject(root);
    wait(editor);
    check(editor.duration() == duration && editor.clipCount() == 4 && editor.sequenceList().size() == 2,
          "Graph durable");
    check(editor.graphics()->items().size() == 1 && editor.graphics()->items().first().toMap()["end"] == 124 && editor.library().first().toMap()["tags"] == "Interview",
          "Layer and tags survive reopening");
    editor.selectClip(audioId);
    check(editor.selectedPart()["volumeKeys"].toList().size() == 1 &&
              editor.selectedPart()["mid"].toDouble() == -3,
          "Reopening restores separated audio automation and EQ");
    check(editor.visibleParts(0, 12).size() == 2, "Only visible parts are returned");
    editor.verticalCut();
    wait(editor);
    check(editor.sequenceList().size() == 3 && !editor.cropWarnings().empty(),
          "Review vertical duplicate independently");
    editor.undo();
    wait(editor);
    auto output = QUrl::fromLocalFile(temp.path() + "/final.mov");
    editor.exportMovie(output);
    check(QTest::qWaitFor([&] { return !editor.exporting(); }, 30000), "Render finished");
    wait(editor);
    check(QFileInfo::exists(output.toLocalFile()), "Multitrack export from editor");
    const auto ids = editor.library();
    auto recorder = temp.filePath("recorder.wav");
    check(QProcess::execute(aureon::media::encoder(),
                            {"-v", "error", "-i", movie, "-vn", "-af", "adelay=250:all=1", "-c:a",
                             "pcm_s16le", recorder}) == 0,
          "Offset recorder fixture");
    editor.reviewImport(QUrl::fromLocalFile(recorder));
    wait(editor);
    editor.acceptImport(false);
    wait(editor);
    const auto recorderId = editor.selectedSourceId();
    editor.interview(ids[0].toMap()["id"].toString(), ids[1].toMap()["id"].toString(), recorderId);
    wait(editor);
    check(editor.clipCount() == 3 && editor.hasAudio(), "Synced master and two cameras");
    const auto parts = editor.visibleParts(0, editor.duration());
    check(std::ranges::any_of(parts,
                              [&](const QVariant& item) {
                                  const auto p = item.toMap();
                                  return p["file"] == recorderId && p["audio"].toBool() &&
                                         p["first"] == 6;
                              }),
          "Waveform sync corrects a quarter-second recorder offset");
    editor.switchAngle(24, 72);
    wait(editor);
    check(editor.clipCount() == 4 && !editor.selectedPart()["sound"].toBool(),
          "Switch only the picture");
    editor.removeSelected(false);
    wait(editor);
    check(editor.clipCount() == 3 && editor.hasAudio(), "Revert a single switch");
    editor.player()->seek(24);
    editor.placeOnTracks(ids[0].toMap()["id"].toString(), 0, 48, 2, -1);
    wait(editor);
    const auto userCutaway = editor.selectedId();
    editor.switchAngle(24, 72);
    wait(editor);
    check(editor.clipCount() == 5 && editor.selectedPart()["videoLane"].toInt() == 3,
          "A switch uses an upper track without overwriting an existing cutaway");
    editor.removeSelected(false);
    wait(editor);
    editor.selectClip(userCutaway);
    check(editor.selectedId() == userCutaway, "Reverting a switch reveals the existing cutaway");
    editor.shiftTrack(false, 1, 0);
    wait(editor);
    editor.switchAngle(80, 100);
    wait(editor);
    check(editor.clipCount() == 5 && editor.selectedPart()["videoLane"].toInt() >= 2,
          "The synchronized angle is still available after track reordering");
    editor.fillRange(QString(), 0, 10, false);
    check(!editor.error().isEmpty(), "Unknown local sources are refused");
    editor.clearError();
    editor.closeProject();
    wait(editor);
    auto moved = temp.filePath("moved");
    check(QDir().mkpath(moved), "Camera card");
    for (int i = 0; i < 2; ++i) {
        auto path = temp.filePath(QString("scene%1.mov").arg(i));
        check(QFile::copy(movie, path), "Linked footage");
        editor.reviewImport(QUrl::fromLocalFile(path));
        wait(editor);
        editor.acceptImport(false);
        wait(editor);
        check(QFile::rename(path, moved + QString("/renamed%1.mov").arg(i)), "Move original");
    }
    auto saved = editor.folder();
    editor.closeProject();
    wait(editor);
    editor.openProject(saved);
    wait(editor);
    check(!editor.ready(), "Disconnected camera card");
    editor.relinkCard(QUrl::fromLocalFile(moved));
    wait(editor);
    check(editor.ready() && editor.library().size() == 2 &&
              editor.library().first().toMap()["duplicate"].toBool(),
          "One camera folder relinks all matching sources and reports duplicates");
    editor.fillRange(editor.library().first().toMap()["id"].toString(), 0, 48, true);
    wait(editor);
    check(editor.selectedPart()["frames"] == 48 && !editor.selectedPart()["sound"].toBool(),
          "Insert local picture only in marked range");

    // Step 3: setClipFades (separate & both), applyTransition (incl. unlinked A/V pair),
    // link/unlink round-trip, PictureRange, and audio crossfade.
    editor.player()->seek(72);
    editor.splitAt(72);
    wait(editor);
    const auto secondPic = editor.visibleParts(0, 240);
    QString baseId;
    for (const auto& v : secondPic) {
        const auto m = v.toMap();
        if (!m["audio"].toBool() && m["linked"].toBool() && m["at"].toInt() == 0) {
            baseId = m["id"].toString();
            break;
        }
    }
    check(!baseId.isEmpty(), "Find linked clip at timeline start");
    editor.selectClip(baseId);
    editor.setClipFades(baseId, 0, 6, 8);
    wait(editor);
    check(editor.selectedPart()["pictureIn"].toInt() == 6 &&
              editor.selectedPart()["pictureOut"].toInt() == 8 &&
              editor.selectedPart()["fadeIn"].toInt() == 0 &&
              editor.selectedPart()["fadeOut"].toInt() == 0,
          "setClipFades(0) edits video fades independently");
    editor.setClipFades(baseId, 1, 10, 12);
    wait(editor);
    check(editor.selectedPart()["pictureIn"].toInt() == 6 &&
              editor.selectedPart()["fadeIn"].toInt() == 10 &&
              editor.selectedPart()["fadeOut"].toInt() == 12,
          "setClipFades(1) edits audio fades independently");
    editor.setClipFades(baseId, 2, 14, 16);
    wait(editor);
    check(editor.selectedPart()["pictureIn"].toInt() == 14 &&
              editor.selectedPart()["pictureOut"].toInt() == 16 &&
              editor.selectedPart()["fadeIn"].toInt() == 14 &&
              editor.selectedPart()["fadeOut"].toInt() == 16,
          "setClipFades(2) edits video and audio fades simultaneously");
    editor.undo();
    wait(editor);
    check(editor.selectedPart()["pictureIn"].toInt() == 6 &&
              editor.selectedPart()["fadeIn"].toInt() == 10,
          "Simultaneous A/V fade edit is one undo step");

    // Detach, shift picture independently / link back.
    editor.separateSoundFor(baseId);
    wait(editor);
    const auto detachedAudio = editor.selectedId();
    check(!editor.selectedPart()["picture"].toBool() && editor.selectedPart()["sound"].toBool(),
          "separateSoundFor detaches audio");
    editor.selectClip(baseId);
    check(editor.canLink() && !editor.linkCandidates(baseId).isEmpty(),
          "Detached clip exposes link candidates");
    // Applying an A/V fade to an unlinked video clip also fades its aligned detached audio.
    editor.applyTransition(baseId, "av-fade-in", "start", 9);
    wait(editor);
    check(editor.selectedPart()["pictureIn"].toInt() == 9, "A/V fade-in hits video clip");
    editor.selectClip(detachedAudio);
    check(editor.selectedPart()["fadeIn"].toInt() == 9, "A/V fade-in hits aligned detached audio");
    editor.linkClips(baseId, detachedAudio);
    wait(editor);
    check(editor.selectedPart()["picture"].toBool() && editor.selectedPart()["sound"].toBool() &&
              editor.selectedPart()["fadeIn"].toInt() == 9 &&
              editor.selectedPart()["pictureIn"].toInt() == 9,
          "linkClips reattaches detached audio and preserves fades");
    const auto origSoundAt = editor.selectedPart()["soundAt"].toInt();
    editor.setPictureRange(editor.first() + 6, editor.end() - 6, editor.selectedPart()["at"].toInt() + 6,
                           editor.selectedPart()["videoLane"].toInt());
    wait(editor);
    check(editor.selectedPart()["soundAt"].toInt() == origSoundAt &&
              editor.selectedPart()["soundLead"].toInt() == 6,
          "setPictureRange shifts picture independently for a J-cut");

    // Unit 1: Centered dual-clip crossfades/dissolves with automatic handle trimming.
    QTemporaryDir xfTemp;
    Studio xfEditor(
        {movie, xfTemp.path() + "/Films", xfTemp.path() + "/cache", xfTemp.path() + "/local.ini"});
    xfEditor.trySample();
    wait(xfEditor);
    const auto xfSource = xfEditor.selectedSourceId();
    xfEditor.place(xfSource, "append");
    wait(xfEditor);
    check(xfEditor.duration() == 480 && xfEditor.clipCount() == 2,
          "Two full-length linked clips placed back to back");
    const auto xfParts = xfEditor.visibleParts(0, 480);
    QString c1Id, c2Id;
    for (const auto& v : xfParts) {
        const auto m = v.toMap();
        if (!m["audio"].toBool() && m["at"].toInt() == 0)
            c1Id = m["id"].toString();
        if (!m["audio"].toBool() && m["at"].toInt() == 240)
            c2Id = m["id"].toString();
    }
    check(!c1Id.isEmpty() && !c2Id.isEmpty(), "Located both full-length clips");
    xfEditor.applyTransition(c2Id, "av-dissolve", "cut", 24);
    wait(xfEditor);
    check(xfEditor.duration() == 456,
          "Auto-trim shortens timeline by 24 frames to create centered overlap handles");
    xfEditor.selectClip(c2Id);
    check(xfEditor.selectedPart()["dissolve"].toInt() == 24 &&
              xfEditor.selectedPart()["audioCrossfade"].toInt() == 24 &&
              xfEditor.first() == 12 && xfEditor.selectedPart()["at"].toInt() == 228,
          "Second clip trimmed 12f at head and joined at 228 with 24f dissolve and crossfade");
    xfEditor.selectClip(c1Id);
    check(xfEditor.end() == 228, "First clip trimmed 12f at tail");
    xfEditor.undo();
    wait(xfEditor);
    check(xfEditor.duration() == 480, "Single undo restores full 480f timeline after auto-trim");

    // Selecting clip 1 and applying audio-crossfade targets seam between clip 1 and clip 2.
    xfEditor.applyTransition(c1Id, "audio-crossfade", "cut", 20);
    wait(xfEditor);
    xfEditor.selectClip(c2Id);
    check(xfEditor.selectedPart()["audioCrossfade"].toInt() == 20 &&
              xfEditor.duration() == 460,
          "Applying audio-crossfade on first clip targets seam with second clip");
    xfEditor.undo();
    wait(xfEditor);

    // Two full-length audio-only clips on A2 with unrelated video on V1: only A2 shifts.
    const auto wav = xfTemp.filePath("bed.wav");
    check(QProcess::execute(aureon::media::encoder(),
                            {"-v", "error", "-i", movie, "-t", "2", "-vn", "-c:a", "pcm_s16le", wav}) ==
              0,
          "Create standalone audio fixture");
    xfEditor.reviewImport(QUrl::fromLocalFile(wav), false, 0);
    wait(xfEditor);
    xfEditor.acceptImport(true);
    wait(xfEditor);
    const auto bedId = xfEditor.selectedSourceId();
    const auto a1Parts = xfEditor.visibleParts(0, 60);
    QString bedClip1;
    int bedLane = -1;
    for (const auto& v : a1Parts) {
        const auto m = v.toMap();
        if (m["audio"].toBool() && m["file"].toString() == bedId) {
            bedClip1 = m["id"].toString();
            bedLane = m["lane"].toInt();
        }
    }
    int exactBedFrames = 0;
    for (const auto& item : xfEditor.library()) {
        const auto m = item.toMap();
        if (m["id"].toString() == bedId)
            exactBedFrames = m["frames"].toInt();
    }
    xfEditor.player()->seek(exactBedFrames);
    xfEditor.place(bedId, "sound", 0, exactBedFrames);
    wait(xfEditor);
    const auto bedClip2 = xfEditor.selectedId();
    check(bedLane >= 0 && exactBedFrames > 24 && bedClip1 != bedClip2,
          "Placed two back-to-back audio-only clips");
    // Ensure both are on the same audio lane before crossfading.
    xfEditor.setSoundRange(0, exactBedFrames, exactBedFrames, bedLane);
    wait(xfEditor);
    xfEditor.selectClip(c2Id);
    const int c2AtBefore = xfEditor.selectedPart()["at"].toInt();
    xfEditor.applyTransition(bedClip2, "audio-crossfade", "cut", 12);
    wait(xfEditor);
    xfEditor.selectClip(c2Id);
    check(xfEditor.selectedPart()["at"].toInt() == c2AtBefore,
          "Lane-local audio crossfade auto-trim does not shift unrelated V1 video");
    xfEditor.selectClip(bedClip2);
    check(xfEditor.selectedPart()["audioCrossfade"].toInt() == 12 &&
              xfEditor.selectedPart()["soundAt"].toInt() == exactBedFrames - 6,
          "Audio-only clips auto-trimmed 6f each side and joined for centered crossfade");

    // Unit 3: Direct audio gain/pan, volume keyframe helpers, motion keyframe move, and clip leveling.
    xfEditor.selectClip(c1Id);
    xfEditor.setClipGain(c1Id, 1.5);
    wait(xfEditor);
    check(std::abs(xfEditor.selectedPart()["gain"].toDouble() - 1.5) < 0.001,
          "setClipGain updates clip gain directly without losing selection");
    xfEditor.undo();
    wait(xfEditor);
    check(std::abs(xfEditor.selectedPart()["gain"].toDouble() - 1.0) < 0.001,
          "Undo restores clip gain to unity");

    xfEditor.setClipPan(c1Id, -0.35);
    wait(xfEditor);
    check(std::abs(xfEditor.selectedPart()["pan"].toDouble() - (-0.35)) < 0.001,
          "setClipPan updates clip pan directly");

    // Target c2Id while c1Id stays selected (supports direct timeline rubber-band drags).
    xfEditor.volumeKeyFor(c2Id, 24, 1.8, false);
    wait(xfEditor);
    xfEditor.selectClip(c2Id);
    auto vks = xfEditor.selectedPart()["volumeKeys"].toList();
    check(vks.size() == 1 && vks.first().toMap()["frame"].toInt() == 24 &&
              std::abs(vks.first().toMap()["gain"].toDouble() - 1.8) < 0.01,
          "volumeKeyFor inserts keyframe on non-selected clip");
    xfEditor.dragVolumeFor(c2Id, 24, 36, 2.2);
    wait(xfEditor);
    vks = xfEditor.selectedPart()["volumeKeys"].toList();
    check(vks.size() == 1 && vks.first().toMap()["frame"].toInt() == 36 &&
              std::abs(vks.first().toMap()["gain"].toDouble() - 2.2) < 0.01,
          "dragVolumeFor moves keyframe in time and gain");
    xfEditor.shiftVolumeSegment(c2Id, 12, 48, 0.5);
    wait(xfEditor);
    vks = xfEditor.selectedPart()["volumeKeys"].toList();
    check(std::abs(vks.first().toMap()["gain"].toDouble() - 2.7) < 0.01,
          "shiftVolumeSegment shifts segment keyframes vertically");
    xfEditor.shiftVolumeSegment(c2Id, 12, 48, 5.0);
    wait(xfEditor);
    vks = xfEditor.selectedPart()["volumeKeys"].toList();
    check(std::abs(vks.first().toMap()["gain"].toDouble() - 4.0) < 0.01,
          "shiftVolumeSegment clamps gain to 4.0");

    // Playhead keyframe shortcuts (audio + video).
    const int c2At = xfEditor.selectedPart()["at"].toInt();
    xfEditor.player()->seek(c2At + 10);
    xfEditor.addVolumeKeyAtPlayhead();
    wait(xfEditor);
    xfEditor.addMotionKeyAtPlayhead();
    wait(xfEditor);
    auto mks = xfEditor.selectedPart()["keys"].toList();
    check(mks.size() == 1 && mks.first().toMap()["frame"].toInt() == 10,
          "addMotionKeyAtPlayhead inserts video motion key at playhead");
    xfEditor.moveMotionKey(c2Id, 10, 30);
    wait(xfEditor);
    mks = xfEditor.selectedPart()["keys"].toList();
    check(mks.size() == 1 && mks.first().toMap()["frame"].toInt() == 30,
          "moveMotionKey moves video motion keyframe preserving values");

    // Enriched partRow metadata for dual-clip transitions, rubber-band lines, and keyframe diamonds.
    const auto allParts = xfEditor.visibleParts(0, xfEditor.duration());
    bool foundAudioMeta = false, foundVideoMeta = false;
    for (const auto& v : allParts) {
        const auto m = v.toMap();
        if (m["id"].toString() == c2Id && m["audio"].toBool())
            foundAudioMeta = m.contains("gain") && m.contains("volumeKeys") &&
                             m.contains("joinedAfter") && m.contains("nextAudioCrossfade") &&
                             m.contains("dissolvePre") && m.contains("dissolvePost");
        if (m["id"].toString() == c2Id && !m["audio"].toBool())
            foundVideoMeta = m.contains("motionKeys") && m.contains("joinedAfter") &&
                             m.contains("nextDissolve") && m.contains("dissolvePre") &&
                             m.contains("dissolvePost") && !m["motionKeys"].toList().isEmpty();
    }
    check(foundAudioMeta && foundVideoMeta,
          "visibleParts exposes audio gain/keys, video motionKeys, and centered transition spans");

    // levelClipAudio non-destructively balances a clip with a 12 dB drop-off in a single undo.
    const auto dropWav = xfTemp.filePath("dropoff.wav");
    {
        QByteArray pcm(aureon::sampleRate * 4 * 4, 0);
        for (aureon::Sample i = 0; i < aureon::sampleRate * 4; ++i) {
            const double amp = i < aureon::sampleRate * 2 ? 5200.0 : 1300.0;
            const auto q = qint16(std::lround(amp * std::sin(6.283185307179586 * 440.0 * i / aureon::sampleRate)));
            qToLittleEndian(q, pcm.data() + i * 4);
            qToLittleEndian(q, pcm.data() + i * 4 + 2);
        }
        QFile f(dropWav);
        check(f.open(QIODevice::WriteOnly), "Open dropoff.wav");
        auto le32 = [&](quint32 v) { char b[4]; qToLittleEndian(v, b); f.write(b, 4); };
        auto le16 = [&](quint16 v) { char b[2]; qToLittleEndian(v, b); f.write(b, 2); };
        f.write("RIFF", 4); le32(36 + quint32(pcm.size())); f.write("WAVEfmt ", 8);
        le32(16); le16(1); le16(2); le32(aureon::sampleRate); le32(aureon::sampleRate * 4);
        le16(4); le16(16); f.write("data", 4); le32(quint32(pcm.size())); f.write(pcm);
    }
    xfEditor.reviewImport(QUrl::fromLocalFile(dropWav), false, 0);
    wait(xfEditor);
    xfEditor.acceptImport(true);
    wait(xfEditor);
    const auto dropSrcId = xfEditor.selectedSourceId();
    QString dropClipId;
    for (const auto& v : xfEditor.visibleParts(0, 120)) {
        const auto m = v.toMap();
        if (m["audio"].toBool() && m["file"].toString() == dropSrcId)
            dropClipId = m["id"].toString();
    }
    check(!dropClipId.isEmpty(), "Imported drop-off clip placed on timeline");
    xfEditor.selectClip(dropClipId);
    const auto revBeforeLevel = xfEditor.revision();
    xfEditor.levelClipAudio(dropClipId);
    wait(xfEditor);
    const auto leveledKeys = xfEditor.selectedPart()["volumeKeys"].toList();
    check(xfEditor.revision() == revBeforeLevel + 1 && leveledKeys.size() >= 2,
          "levelClipAudio inserts sparse editable volume keyframes in one undoable edit");
    xfEditor.undo();
    wait(xfEditor);
    check(std::abs(xfEditor.selectedPart()["gain"].toDouble() - 1.0) < 0.001 &&
              xfEditor.selectedPart()["volumeKeys"].toList().isEmpty(),
          "Undo restores original unity gain and clears leveling keyframes");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([&] { drive(app.arguments().at(1)); });
}

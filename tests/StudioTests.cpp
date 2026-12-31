#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "providers/Connections.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon::desktop;
namespace {
struct MemoryVault final : aureon::providers::Vault {
    QMap<QString, QByteArray> values;
    void save(const QString& alias, const QByteArray& bytes) override { values.insert(alias, bytes); }
    QByteArray read(const QString& alias) override { return values.value(alias); }
    void remove(const QString& alias) override { values.remove(alias); }
};
template <class Condition> void waitFor(Condition checkState, const char* description, int limit = 10000) {
    check(QTest::qWaitFor(checkState, limit), description);
}
void wait(Studio& editor, int limit = 10000,
          std::source_location where = std::source_location::current()) {
    const auto name = editor.job();
    check(QTest::qWaitFor([&] { return !editor.busy(); }, limit),
          "Project task did not finish: " + name.toStdString(), where);
    check(editor.error().isEmpty(), editor.error().toStdString(), where);
}
void stemCut(const QString& fixture) {
    QTemporaryDir temp;
    Studio editor(
        {fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"});
    editor.trySample();
    wait(editor);
    const auto original = editor.sequenceList().first().toMap()["id"].toString();
    // A track the editor already named keeps its name and stays free for its own sound.
    editor.addTrack(true);
    wait(editor);
    editor.labelTrack(true, 1, "Dialogue", 3);
    wait(editor);
    editor.matchCut(false, true, false, true, true);
    wait(editor, 60000);
    check(editor.tracks()[2].toMap()["label"] == "Dialogue" &&
              editor.tracks()[2].toMap()["contents"].toString().isEmpty() &&
              editor.tracks()[1].toMap()["label"] == "Effects" &&
              editor.tracks()[3].toMap()["label"] == "Music" &&
              editor.tracks()[4].toMap()["label"] == "Score",
          "Matching a cut leaves named tracks alone");
    editor.switchCut(original);
    wait(editor);
    editor.undo();
    wait(editor);
    editor.undo();
    wait(editor);
    editor.matchCut(false, true, false, true);
    wait(editor, 60000);
    const auto tracks = editor.tracks();
    check(editor.duration() == 240 && editor.sequenceList().size() == 3 && tracks.size() == 3 &&
              tracks[1].toMap()["contents"] == "Effects" && tracks[2].toMap()["contents"] == "Music" &&
              tracks[2].toMap()["muted"].toBool(),
          "New cut has two aligned, separately controlled tracks and starts with music muted");
    editor.setTrack(1, false, false, .4, 0);
    wait(editor);
    const auto folder = editor.folder();
    editor.closeProject();
    wait(editor);
    editor.openProject(folder);
    wait(editor);
    check(editor.tracks().last().toMap()["gain"].toDouble() == .4 && editor.duration() == 240,
          "Stem edits persist on reopen");
    editor.switchCut(original);
    wait(editor);
    check(editor.tracks().size() == 2 && editor.duration() == 240, "Original mix remains available");
    editor.splitAt(120);
    wait(editor);
    editor.matchCut(true, true, true, true, true);
    wait(editor, 60000);
    check(editor.tracks().size() == 4 && editor.clipCount() == 7 &&
              editor.tracks().last().toMap()["label"] == "Score" && editor.duration() == 240,
          "Two editable parts per stem plus one continuous score across the cut");
    editor.exportMovie(QUrl::fromLocalFile(temp.filePath("Matched.mp4")));
    waitFor([&] { return !editor.exporting(); }, "Export matched cut", 60000);
    check(editor.error().isEmpty() && QFileInfo(temp.filePath("Matched.mp4")).size() > 0,
          "Export stems and score");
}
void workflow(const QString& fixture) {
    QTemporaryDir temp;
    Paths paths{fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"};
    Studio editor(paths);
    QSignalSpy creations(&editor, &Studio::projectCreated);
    check(!editor.editing() && editor.recent().isEmpty(), "Starts at Projects");
    editor.createProject("Before the Rain", editor.home());
    wait(editor);
    check(editor.guideVisible() && editor.guideStep() == 0 && !editor.occupied(),
          "Guide begins on a real empty timeline");
    editor.skipGuide();
    check(!editor.guideVisible(), "Dismiss guide");
    editor.resumeGuide();
    check(editor.guideStep() == 0 && editor.guideVisible(), "Resume first unmet goal");
    editor.reviewImport(QUrl::fromLocalFile(fixture));
    wait(editor);
    check(editor.importReady() && !editor.occupied() && editor.guideStep() == 0,
          "Probe alone cannot advance the guide");
    editor.acceptImport(false);
    wait(editor);
    check(editor.ready() && editor.duration() == 240 && editor.selected() && editor.guideStep() == 1,
          "First clip");
    check(editor.sourceName() == "Golden Hour.mov" && editor.hasAudio(), "Bin item and audio");
    editor.select(false);
    editor.trim(0, 192, editor.revision());
    check(!editor.error().isEmpty() && editor.duration() == 240 && editor.guideStep() == 1,
          "Unselected trim rejected");
    editor.clearError();
    editor.select(true);
    editor.trim(0, 192, editor.revision());
    wait(editor);
    check(editor.duration() == 192 && editor.canUndo() && editor.guideStep() == 2,
          "Successful trim advances");
    editor.guideBack();
    check(editor.guideStep() == 1 && editor.duration() == 192, "Back changes explanation only");
    editor.resumeGuide();
    check(editor.guideStep() == 2, "Resume after trim");
    editor.undo();
    wait(editor);
    check(editor.duration() == 240 && editor.canRedo() && editor.guideStep() == 1,
          "Undo reopens a guide goal");
    editor.redo();
    wait(editor);
    check(editor.duration() == 192 && editor.revision() == 4, "Redo");
    editor.save();
    wait(editor);
    const auto project = editor.folder();
    editor.closeProject();
    wait(editor);
    check(!editor.editing() && editor.recent().size() == 1, "Return to Projects");
    const auto covers = editor.recent().first().toMap()["covers"].toStringList();
    check(covers.size() == 5 && covers.first().endsWith("/19") && covers.last().endsWith("/172"),
          "Recent projects sample five points inside the trimmed cut");
    editor.openProject(project);
    wait(editor);
    check(editor.ready() && editor.duration() == 192 && editor.guideStep() == 2, "Reload cut");
    QSignalSpy done(&editor, &Studio::exportReady);
    auto movie = QUrl::fromLocalFile(temp.path() + "/Eight.mov");
    editor.exportMovie(movie);
    editor.undo();
    wait(editor);
    waitFor([&] { return !editor.exporting(); }, "Export finished");
    check(editor.error().isEmpty(), editor.error().toStdString());
    check(done.size() == 1 && done[0][1].toInt() == 4 && editor.duration() == 240 &&
              QFile::exists(movie.toLocalFile()) && editor.guideStep() == 1,
          "Late render preserves newer edits");
    editor.redo();
    wait(editor);
    editor.exportMovie(movie);
    waitFor([&] { return !editor.exporting(); }, "Failed export finished");
    check(!editor.error().isEmpty() && done.size() == 1 && editor.guideStep() == 2,
          "No false completion");
    editor.clearError();
    editor.exportMovie(QUrl::fromLocalFile(temp.path() + "/Success.mov"));
    waitFor([&] { return !editor.exporting(); }, "Retry");
    check(done.size() == 2 && !editor.guideVisible(),
          "Only a successful current render completes the guide");
    check(editor.lastExport().value("revision").toInt() == editor.revision() &&
              editor.lastExport().value("movie").toUrl() ==
                  QUrl::fromLocalFile(temp.path() + "/Success.mov"),
          "Receipt stores exact output location and cut");
    check(editor.movieFormat(QUrl::fromLocalFile(temp.path() + "/name.one.mov"), "mp4").toLocalFile() ==
              temp.path() + "/name.one.mp4",
          "Switching export format preserves the basename and folder");
    check(editor.movieFolder(editor.lastExport().value("movie").toUrl()).toLocalFile() == temp.path(),
          "Show in folder resolves the correct directory");
    editor.replayGuide();
    check(editor.guideStep() == 0 && editor.guideVisible(), "Replay from Help");
    editor.closeProject();
    wait(editor);
    editor.trySample();
    wait(editor);
    check(creations.count() == 1,
          "Only New Project triggers setup, not adding a clip, reopening or the sample");
    check(editor.ready() && editor.isSample() && editor.duration() == 240 && editor.guideStep() == 1,
          "Try sample creates independent project");
    check(!editor.selectedSourceId().isEmpty() &&
              editor.selectedSourceId() == editor.selectedPart().value("source").toString(),
          "selectedSourceId matches selectedPart without full map lookup");
    check(!editor.hasMarker(12), "No marker before adding one");
    editor.markAt(12);
    wait(editor);
    check(editor.hasMarker(12) && !editor.hasMarker(13), "Binary marker lookup reflects sequence");
    editor.undo();
    wait(editor);
    check(!editor.hasMarker(12), "Undo clears marker lookup");
    waitFor([&] { return editor.player()->presented() == 0; }, "Frame ready for histogram");
    const auto luma = editor.histogram(0);
    const auto red = editor.histogram(1);
    const auto green = editor.histogram(2);
    const auto blue = editor.histogram(3);
    check(luma.size() == 64 && red.size() == 64 && green.size() == 64 && blue.size() == 64,
          "Single-pass histogram populates all four channels");
    editor.lockLane(false, true);
    wait(editor);
    check(!editor.canTrim() && editor.videoLocked(), "Lock picture");
    editor.undo();
    wait(editor);
    editor.removeClip();
    wait(editor);
    check(!editor.occupied() && editor.canUndo(), "Remove from timeline");
    editor.undo();
    wait(editor);
    check(editor.ready(), "Undo remove reopens media");
}
void missingFile(const QString& fixture) {
    QTemporaryDir temp;
    Paths paths{fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"};
    QUrl saved;
    const auto link = temp.path() + "/linked.mov";
    const auto moved = temp.path() + "/moved.mov";
    const auto failed = QUrl::fromLocalFile(temp.path() + "/missing.mov");
    check(QFile::copy(fixture, link), "Create moveable original");
    {
        Studio editor(paths);
        QSignalSpy created(&editor, &Studio::projectCreated);
        editor.drop(QUrl::fromLocalFile(link));
        wait(editor);
        editor.acceptImport(false);
        wait(editor);
        check(created.size() == 1, "A first imported clip creates a project eligible for setup");
        saved = editor.folder();
        editor.trim(24, 216, editor.revision());
        wait(editor);
        editor.duplicateSequence("Second cut");
        wait(editor);
        editor.skipGuide();
        check(QFile::rename(link, moved), "Move the original while editing");
        editor.exportMovie(failed);
        waitFor([&] { return !editor.exporting() && !editor.busy(); }, "Detect moved original");
        check(editor.error().contains("missing") && !editor.ready() &&
                  editor.unavailable().contains(link),
              "A failed original check immediately offers Locate instead of stale preview");
        check(!QFile::exists(failed.toLocalFile()), "No export from cached media");
    }
    {
        Studio reopened(paths);
        check(reopened.recent().size() == 1 &&
                  reopened.recent().first().toMap().value("folder").toUrl() == saved,
              "Local recents survive a fresh session");
        reopened.openProject(saved);
        wait(reopened);
        check(reopened.occupied() && !reopened.ready() && reopened.unavailable().contains("linked.mov"),
              "Missing clip keeps the original name and range");
        reopened.reviewImport(QUrl::fromLocalFile(moved), true);
        wait(reopened);
        reopened.acceptImport(false);
        wait(reopened);
        check(reopened.ready() && reopened.duration() == 192 && reopened.first() == 24 &&
                  !reopened.guideVisible(),
              "Exact relink preserves cut and local guide dismissal");
        reopened.undo();
        wait(reopened);
        check(!reopened.ready() && reopened.sourceLocation() == link,
              "Undo relink restores the former locator");
        reopened.redo();
        wait(reopened);
        check(reopened.ready() && reopened.sourceLocation() == moved, "Redo restores playback");
        const auto current = reopened.sequenceId();
        for (const auto& row : reopened.sequenceList())
            if (row.toMap()["id"] != current)
                reopened.switchCut(row.toMap()["id"].toString());
        wait(reopened);
        check(reopened.sequenceId() != current && reopened.ready() && reopened.sourceLocation() == moved,
              "Locating a file once is enough for every cut");
        QSignalSpy copied(&reopened, &Studio::copyReady);
        reopened.collectAt(reopened.home());
        wait(reopened);
        check(copied.count() == 1, "A located project can still become a portable copy");
    }
}
void portable(const QString& fixture) {
    QTemporaryDir temp;
    Paths paths{fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"};
    Studio editor(paths);
    editor.trySample();
    editor.cancel();
    wait(editor);
    check(!editor.editing() && QDir(paths.home).entryList({"*.aureon"}, QDir::Dirs).isEmpty(),
          "Cancelling before the first import leaves no empty project");
    editor.trySample();
    wait(editor);
    const auto folder = editor.folder().toLocalFile();
    editor.save();
    wait(editor);
    QSignalSpy copied(&editor, &Studio::copyReady);
    editor.collectAt(editor.home());
    wait(editor);
    check(copied.count() == 1 &&
              QFileInfo(copied.first().at(0).toUrl().toLocalFile() + "/project.sqlite").isFile() &&
              editor.folder().toLocalFile() == folder,
          "Collect to a new folder while keeping the current cut open");
    editor.skipGuide();
    editor.closeProject();
    wait(editor);
    const auto moved = temp.path() + "/Moved.aureon";
    check(QDir().rename(folder, moved), "Move managed project");
    editor.drop(QUrl::fromLocalFile(moved + "/"));
    wait(editor);
    check(editor.isSample() && editor.ready() && !editor.guideVisible(),
          "Moved managed project keeps sample and guide state");
    editor.resumeGuide();
    check(editor.guideStep() == 1 && editor.guideVisible(), "Resume sample after move");
    editor.trim(0, 100, 0);
    check(editor.duration() == 240 && editor.error().contains("changed"),
          "Stale drag cannot alter a newer edit");
    editor.clearError();
    editor.closeProject();
    wait(editor);
    QFile corrupt(moved + "/project.sqlite");
    check(corrupt.open(QIODevice::WriteOnly) && corrupt.write("bad") == 3, "Broken database");
    corrupt.close();
    editor.openProject(QUrl::fromLocalFile(moved));
    waitFor([&] { return !editor.busy(); }, "Detect damage");
    check(!editor.error().isEmpty() && editor.canRecover(), "Show backup recovery only when available");
    editor.recoverBackup();
    wait(editor);
    check(editor.ready() && editor.folder().toLocalFile() != moved && editor.duration() == 240 &&
              QFileInfo(moved + "/project.sqlite").size() == 3,
          "Open a restored copy without touching the damaged project");
}
void clipExtensions(const QString& fixture) {
    QTemporaryDir temp;
    Studio editor(
        {fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"});
    editor.trySample();
    wait(editor);
    const auto clipId = editor.selectedId();
    const auto beforeDur = editor.duration();
    const auto beforeMax = editor.total();
    // Local video+audio tail extend (Hold mode for fast test).
    editor.extendClipLocally(clipId, 2, false, 24, 1, true);
    wait(editor, 60000); // Render and validate a new movie.
    check(editor.duration() == beforeDur + 24 && editor.total() == beforeMax + 24,
          "Local tail extend adds footage beyond original clip end");
    editor.undo();
    wait(editor);
    check(editor.duration() == beforeDur && editor.total() == beforeMax,
          "Undo restores original pre-extension clip and duration");

    // Local audio-only head extend on a linked clip.
    editor.extendClipLocally(clipId, 1, true, 12, 0, true);
    wait(editor, 60000);
    check(editor.selectedPart()["soundMaxFrames"].toInt() == beforeMax + 12 &&
              editor.selectedPart()["soundSource"].toString() != editor.selectedSourceId(),
          "Audio-only local extend uses a separate extended audio source");
    editor.undo();
    wait(editor);
    check(editor.selectedPart()["soundMaxFrames"].toInt() == beforeMax,
          "Undo restores original linked audio source");

    // Offline AI extension plan -> approve -> extensionReady -> applyClipExtension.
    auto& film = *editor.film();
    check(!film.extensionModels(2).isEmpty() && !film.extensionModels(1).isEmpty(),
          "Extension models available for video and audio");
    QSignalSpy extReady(&film, &Film::extensionReady);
    film.planClipExtension(clipId, 2, false, 1, "local.story", "Continue smoothly", false);
    wait(editor);
    check(!film.review().isEmpty(), "planClipExtension opens approval review");
    film.approveReview();
    waitFor([&] { return extReady.size() == 1 && !film.working() && !editor.busy(); },
            "Extension take finishes and emits extensionReady", 60000);
    const auto info = extReady.first().first().toMap();
    check(info["clipId"].toString() == clipId && info["frames"].toInt() == 24,
          "extensionReady carries clip and frame metadata");
    editor.applyClipExtension(clipId, info["takeId"].toString(), 2, false, 24, true);
    wait(editor, 60000);
    // The take opens on the frame it continues, so one of its 24 frames is not new.
    check(editor.duration() == beforeDur + 23 && editor.total() == beforeMax + 23,
          "applyClipExtension stitches the generated take without a frozen frame");
    editor.undo();
    wait(editor);
    check(editor.duration() == beforeDur, "Undo cleanly removes stitched AI extension");

    // Repeating planClipExtension on the same clip must not throw duplicate asset name error.
    film.planClipExtension(clipId, 2, false, 1, "local.story", "Continue again", false);
    wait(editor);
    check(editor.error().isEmpty() && !film.review().isEmpty(),
          "Repeat planClipExtension succeeds with unique edge-frame asset name");
    film.discardReview();
    film.planClipExtension(clipId, 2, true, 1, "local.story", "Only the dark den.", false, true);
    wait(editor);
    const auto opening = QJsonDocument::fromVariant(film.review()).toJson();
    check(opening.contains("rewound") && opening.contains("out of sight completely") &&
              opening.contains("Only the dark den."),
          "Footage before the clip is ordered from its first frame back to an empty opening");
    film.discardReview();

    // estimateExtension snaps Muse Video 2 duration from 2s to minSeconds=4s ($0.32).
    const auto snappedEst = film.estimateExtension("fal.muse2-start", clipId, 2, false);
    check(snappedEst["snappedSeconds"].toInt() == 4 && snappedEst["price"].toString() == "$0.32",
          "estimateExtension snaps requested duration to model minSeconds before quoting");

    // preferredExtensionModel keeps model family consistency when extending clips.
    const auto musePref = film.preferredExtensionModel(clipId, 2, false);
    check(musePref.contains("routeId") && musePref.contains("matched"),
          "preferredExtensionModel returns structured selection info");

    // Verify Muse Video 2 / Kling / Veo family matching with an online mock fal connection.
    auto runtime = std::make_shared<aureon::providers::Runtime>();
    runtime->vault = std::make_shared<MemoryVault>();
    Studio onlineEditor({fixture, temp.path() + "/Movies2", temp.path() + "/Cache2",
                         temp.path() + "/online.ini", runtime});
    onlineEditor.trySample();
    wait(onlineEditor);
    const auto oClipId = onlineEditor.selectedId();
    auto& oFilm = *onlineEditor.film();
    oFilm.saveConnection("fal", "Studio", "", "test-key");
    wait(onlineEditor);
    oFilm.setOnline(true);
    const auto start = oFilm.defaults()["motion"].toString();
    int top = 0;
    for (const auto& entry : oFilm.choices("motion"))
        if (const auto m = entry.toMap(); m["minRefs"].toInt() == 0)
            top = std::max(top, m["elo"].toInt());
    check(start == "fal.muse2" && top == 1260,
          "Start on the connected video model with the highest Elo");
    oFilm.saveConnection("runway", "Second", "", "test-key");
    wait(onlineEditor);
    check(oFilm.defaults()["motion"] == start, "Another account never changes the model");

    oFilm.prefer("motion", "fal.muse2");
    check(oFilm.preferredExtensionModel(oClipId, 2, false)["routeId"].toString() == "fal.muse2-continue",
          "Muse Video 2 selects continue-video for >=4s tail extension");
    check(oFilm.preferredExtensionModel(oClipId, 2, true)["routeId"].toString() == "fal.muse2-start",
          "Muse Video 2 selects image-to-video for head extension");

    onlineEditor.trim(0, 48, onlineEditor.revision());
    wait(onlineEditor);
    check(oFilm.preferredExtensionModel(oClipId, 2, false)["routeId"].toString() == "fal.muse2-start",
          "Muse Video 2 falls back to image-to-video when clip is shorter than 4s");
    bool hasContinue = false;
    for (const auto& entry : oFilm.extensionModels(2, oClipId, false))
        if (entry.toMap()["id"].toString() == "fal.muse2-continue")
            hasContinue = true;
    check(!hasContinue, "extensionModels omits fal.muse2-continue when clip is shorter than 4s");
    onlineEditor.undo();
    wait(onlineEditor);

    bool checkedContinue = false;
    bool checkedMuseStart = false;
    for (const auto& entry : oFilm.extensionModels(2, oClipId, false)) {
        const auto m = entry.toMap();
        if (m["id"].toString() == "fal.muse2-continue") {
            check(m["benchmark"].toBool() && m.contains("elo") && m["elo"].toInt() == 0,
                  "extensionModels exposes benchmark and elo fields on fal.muse2-continue");
            checkedContinue = true;
        } else if (m["id"].toString() == "fal.muse2-start") {
            check(m["benchmark"].toBool() && m["elo"].toInt() == 1185,
                  "extensionModels exposes benchmark and Elo 1185 on fal.muse2-start");
            checkedMuseStart = true;
        }
    }
    check(checkedContinue && checkedMuseStart,
          "extensionModels includes both Muse Video 2 continuation and start-image routes");

    oFilm.prefer("motion", "fal.kling");
    check(oFilm.preferredExtensionModel(oClipId, 2, false)["routeId"].toString() == "fal.animate",
          "Kling maps to fal.animate for model consistency");
    oFilm.prefer("motion", "fal.veo");
    check(oFilm.preferredExtensionModel(oClipId, 2, false)["routeId"].toString() == "fal.veo-start",
          "Veo maps to fal.veo-start for model consistency");
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        stemCut(app.arguments().at(1));
        missingFile(app.arguments().at(1));
        portable(app.arguments().at(1));
        workflow(app.arguments().at(1));
        clipExtensions(app.arguments().at(1));
    });
}

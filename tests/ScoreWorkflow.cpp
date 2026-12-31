#include "Concert.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "creative/Clearing.hpp"
#include "media/Music.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
constexpr int patience = 90000;
bool mac = false; // Taking music out needs one.
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, patience), "Project task");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void played(Studio& editor) {
    auto& film = *editor.film();
    check(QTest::qWaitFor([&] { return !editor.busy() && !film.working() && !film.scoring()["underway"].toInt(); }, patience), "The score arrives");
    QTest::qWait(60);
    wait(editor);
}
QString bring(Studio& studio, const QString& file, int soundAt = -1) {
    studio.reviewImport(QUrl::fromLocalFile(file), false, soundAt);
    wait(studio);
    studio.acceptImport(true);
    wait(studio);
    return studio.selectedId();
}
ProjectView project(const Studio& studio) { return Project::open(studio.folder().toLocalFile())->read(); }
// What a clip plays, as the project has it on disk.
struct Heard {
    QString name;
    QByteArray pcm;
};
Heard heard(const Studio& studio, const QString& cache, const QString& clip) {
    const auto view = project(studio);
    const auto& file = view.library.at(view.sequence.get(clip.toStdString()).audioSource().id);
    return {QString::fromStdString(file.name), media::Engine(cache).open(studio.folder().toLocalFile(), file, {})->pcm};
}
size_t filesIn(const Studio& studio) { return project(studio).library.size(); }

void theOrchestraTakesOver(const QString& movie) {
    Stage set(movie);
    Studio studio(set.paths(movie));
    auto& film = *studio.film();
    const auto cache = set.dir.filePath("listen");
    studio.createProject("Woods", studio.home());
    wait(studio);
    const auto forest = bring(studio, set.forest), meadow = bring(studio, set.meadow), song = bring(studio, set.song, 240);
    const auto before = project(studio).sequence;
    const auto sameAsBefore = [&] {
        auto now = project(studio).sequence;
        return now.clips == before.clips;
    };
    check(film.scoring()["canClear"].toBool() == mac && !film.scoring()["cleared"].toBool() && film.scoring()["shots"].toBool(), "The shots come with their own sound");
    check(film.performers().last().toMap()["id"].toString().isEmpty() && film.estimateScore("")["cost"] == 0, "The built-in orchestra is free");

    // Without clearing, a score lies on top as it always did.
    film.makeScore("Hopeful", "local", false, "", false);
    wait(studio);
    check(!film.score().isEmpty() && !film.scoring()["cleared"].toBool() && heard(studio, cache, forest).name == "Forest.mov", "The shots keep their music when asked to");
    studio.undo();
    wait(studio);
    check(sameAsBefore(), "Nothing is left of it");

    QStringList told;
    QObject::connect(&studio, &Studio::notice, [&](const QString& text) { told << text; });
    film.makeScore("Hopeful", "local");
    wait(studio);
    check(!film.score().isEmpty() && film.scoring()["cleared"].toBool() == mac, "One score plays, and nothing plays under it");
    if (!mac)
        return;
    check(told.last().contains("gone"), "The filmmaker is told what left: " + told.last().toStdString());
    const auto clear = heard(studio, cache, forest);
    check(clear.name == "Forest (without its music).wav" && gone(set.music, clear.pcm) > 14, "The tune left the first shot");
    check(std::abs(levelOf(clear.pcm, sampleRate, 6 * sampleRate) - levelOf(wind(7, .02), sampleRate, 6 * sampleRate)) < 2, "Its wind did not");
    check(heard(studio, cache, meadow).name == "Meadow.mov", "A shot without music plays the recording it came with");
    check(heard(studio, cache, song).name == "Song.wav", "A song the filmmaker added stays");
    const auto files = filesIn(studio);
    studio.undo();
    wait(studio);
    check(sameAsBefore() && film.score().isEmpty(), "One undo brings back the film as it was");
    studio.redo();
    wait(studio);

    // Another score starts from the shots as they are, and nothing is listened to again.
    const auto first = film.score()["clip"];
    const int music = project(studio).sequence.get(first.toString().toStdString()).sound->lane;
    studio.setTrack(music, true, false, .8, 0);
    wait(studio);
    film.makeScore("Hopeful", "local", true);
    wait(studio);
    const auto mix = project(studio).sequence.audio[music];
    check(!mix.muted && mix.gain == .8 && mix.name == "Score", "A new score is heard, even where the last one was muted");
    check(film.score()["clip"] != first && filesIn(studio) == files + 1 && heard(studio, cache, forest).name == clear.name, "A new score is all that changes");

    film.ownMusic();
    wait(studio);
    check(!film.scoring()["cleared"].toBool() && heard(studio, cache, forest).name == "Forest.mov" && !film.score().isEmpty(), "The shots’ own music comes back under the score");
    const auto folder = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(folder);
    wait(studio);
    film.takeMusicOut();
    wait(studio);
    check(film.scoring()["cleared"].toBool() && filesIn(studio) == files + 1 && heard(studio, cache, forest).name == clear.name, "It leaves again at once, even after a restart");
    film.takeMusicOut();
    wait(studio);
    check(film.scoring()["cleared"].toBool(), "Asking twice changes nothing");

    // A shot on a locked track is left alone, and the filmmaker hears why.
    film.ownMusic();
    wait(studio);
    studio.selectClip(forest);
    const auto lane = studio.selectedPart()["audioLane"].toInt();
    studio.toggleTrack(true, lane, "lock");
    wait(studio);
    film.takeMusicOut();
    wait(studio);
    check(told.last().contains("locked"), "Locked shots are named: " + told.last().toStdString());
    studio.toggleTrack(true, lane, "lock");
    wait(studio);

    // A quick cut with a score starts from clear shots as well, and the open cut stays as it was.
    const auto open = studio.sequenceId();
    film.quickEdit("Hopeful", false, {}, "story", 0, true, true);
    wait(studio);
    check(studio.sequenceId() != open && !film.score().isEmpty() && film.scoring()["cleared"].toBool(), "A quick cut has one score");
    studio.switchCut(open);
    wait(studio);
    check(!film.scoring()["cleared"].toBool(), "The cut it came from does not change");
}

void aServicePlaysTheScore(const QString& movie) {
    Stage set(movie);
    const auto piece = tune(13, .5, 3);
    Concert hall(set, piece);
    Studio studio(set.paths(movie));
    auto& film = *studio.film();
    const auto cache = set.dir.filePath("listen");
    QStringList told;
    QObject::connect(&studio, &Studio::notice, [&](const QString& text) { told << text; });
    studio.createProject("Woods", studio.home());
    wait(studio);
    const auto forest = bring(studio, set.forest);
    bring(studio, set.meadow);
    const QString who = "fal.score";
    check(film.performers().first().toMap()["id"] == who && film.performers().size() == 2, "Two can play");

    // The price and what is missing are known before anything happens.
    check(film.estimateScore(who)["issue"].toString().contains("Connect fal") && film.estimateScore(who)["cost"] == 600000, "It needs an account");
    film.makeScore("Hopeful", "local", false, who);
    check(studio.error().contains("Connect fal") && !studio.busy(), "Nothing starts without one");
    studio.clearError();
    film.saveConnection("fal", "Studio", "", "test-key");
    wait(studio);
    film.setOnline(true);
    film.setBudget(0);
    check(film.estimateScore(who)["issue"].toString().contains("$0"), "A limit of nothing is said plainly");
    film.setBudget(.5);
    check(film.estimateScore(who)["issue"].toString().contains("limit") && film.estimateScore(who)["suggestedLimit"].toDouble() >= .6, "The project limit holds");
    film.setBudget(5);
    check(film.estimateScore(who)["issue"].toString().isEmpty() && film.estimateScore(who)["account"] == "Studio" && hall.asked.isEmpty(), "Ready to order");

    // A refused order leaves the film as it was.
    hall.refuse = true;
    film.makeScore("Hopeful", "local", false, who);
    played(studio);
    check(film.score().isEmpty() && !film.scoring()["cleared"].toBool() && !film.scoring()["waiting"].toBool(), "Without a score the shots keep their music");
    hall.refuse = false;

    // The editor goes on working while it is being played.
    hall.finished = false;
    film.makeScore("Hopeful. End quietly.", "local", false, who);
    check(QTest::qWaitFor([&] { return !studio.busy() && hall.asked.size() == 1; }, patience), "The order goes out");
    wait(studio);
    check(film.scoring()["underway"] == 1 && film.batch()["activeScores"] == 1 && !film.batch()["activeVideos"].toInt() && !film.videoWorking(), "A score is not a shot");
    film.makeScore("Again", "local", false, who);
    check(studio.error().contains("being played"), "One at a time");
    studio.clearError();
    const auto body = hall.asked.first();
    const auto chunks = body["composition_plan"].toObject()["chunks"].toArray();
    double length = 0;
    for (const auto part : chunks)
        length += part.toObject()["duration_ms"].toDouble() / 1000;
    check(body.size() == 2 && std::abs(length - studio.duration() / 24.) < .05, "Only a description leaves this computer, as long as the film");
    studio.setClipGain(forest, .5);
    wait(studio);
    hall.finished = true;
    played(studio);
    check(!film.score().isEmpty() && film.takes().isEmpty() && !film.scoring()["waiting"].toBool(), "The score is in the film, not among the takes");
    const auto now = heard(studio, cache, film.score()["clip"].toString());
    check(likeness(now.pcm, piece, sampleRate, 11 * sampleRate) > .98 && now.name.endsWith("(score).wav"), "It is what the service played");
    studio.selectClip(forest);
    check(studio.selectedPart()["gain"] == .5, "Edits made in the meantime stay");
    if (mac) {
        check(film.scoring()["cleared"].toBool() && gone(set.music, heard(studio, cache, forest).pcm) > 14, "The music of the shots left when the score came");
        check(told.last().contains("gone"), "And the filmmaker knows");
    }
    studio.undo();
    wait(studio);
    check(film.score().isEmpty() && !film.scoring()["cleared"].toBool(), "Undo takes both back in one step");
    studio.redo();
    wait(studio);

    // It arrives while another cut is open, and waits for its own.
    const auto own = studio.sequenceId(), first = film.score()["clip"].toString();
    film.quickEdit("", false, {}, "story", 0, true, false);
    wait(studio);
    const auto other = studio.sequenceId();
    studio.switchCut(own);
    wait(studio);
    hall.finished = false;
    film.makeScore("Slower", "local", true, who);
    check(QTest::qWaitFor([&] { return !studio.busy() && hall.asked.size() == 2; }, patience), "Another order goes out");
    wait(studio);
    studio.switchCut(other);
    wait(studio);
    hall.finished = true;
    played(studio);
    check(told.last().contains("Open the cut") && film.scoring()["waiting"].toBool(), "The filmmaker is told where it belongs");
    const auto folder = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(folder);
    wait(studio);
    check(film.scoring()["waiting"].toBool(), "It still waits after a restart");
    studio.switchCut(own);
    wait(studio);
    film.placeScore();
    wait(studio);
    check(film.score()["clip"] != first && !film.scoring()["waiting"].toBool() && hall.asked.size() == 2, "Then it goes in without being paid for again");
}

// Hears one line in a shot by its length: the old one, then what the narrator says.
void writeEarsFor(const QString& helper) {
    write(helper, R"SH(#!/bin/sh
size=$(($(wc -c < "$1") / 800))
case $size in
  32[0-9]) echo '{"words":[[2.0,2.6,"The"],[2.6,3.4,"harbor"],[3.4,5.0,"sleeps."]]}';;
  3[34][0-9]) echo '{"words":[[2.0,2.2,"The"],[2.2,2.5,"harbor"],[2.5,2.7,"sleeps."]]}';;
  *) echo '{"words":[]}';;
esac
)SH",
          true);
}
void clearingAndTheNarratorShareAShot(const QString& movie) {
    if (!mac)
        return;
    QTemporaryDir dir;
    const auto ears = dir.filePath("ears"), said = dir.filePath("line.wav");
    writeEarsFor(ears);
    const auto music = tune(8, .3), voice = speak("The harbor sleeps under a blanket of fog.", "Daniel");
    const auto scene = mixed(mixed(wind(8, .01), music), voice, 2 * sampleRate);
    const auto path = shot(movie, dir.filePath("Harbor.mov"), scene);
    creative::writeStereo(said, QByteArray(sampleRate, 0) + speak("The harbor sleeps.", "Fred") + QByteArray(sampleRate, 0));
    Studios service;
    service.line = contents(said);
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    runtime->wire = [&](const Packet& packet, const media::Work&) { return service.answer(packet); };
    Studio studio({movie, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime, ears});
    auto& film = *studio.film();
    const auto cache = dir.filePath("listen");
    studio.createProject("Harbor", studio.home());
    wait(studio);
    const auto harbor = bring(studio, path);
    film.saveConnection("fal", "Studio", "", "test-key");
    wait(studio);
    film.setOnline(true);
    film.setBudget(1);
    const auto narrate = [&](const QString& text) {
        film.readNarration();
        wait(studio);
        auto lines = film.narration()["lines"].toList();
        check(lines.size() == 1, "One line is found");
        auto row = lines[0].toMap();
        row["text"] = text;
        lines[0] = row;
        film.recordNarration(lines, {{"route", "fal.voices"}, {"name", "George"}});
        check(QTest::qWaitFor([&] { return !studio.busy() && !film.working() && !film.narration()["underway"].toInt(); }, patience), "The line is recorded");
        QTest::qWait(60);
        wait(studio);
    };
    // The music leaves first. The new voice goes into the shot as it plays now.
    film.takeMusicOut();
    wait(studio);
    const auto calm = heard(studio, cache, harbor);
    check(calm.name == "Harbor (without its music).wav" && gone(music, calm.pcm) > 10, "The music left");
    check(likeness(calm.pcm, mixed(QByteArray(8 * sampleRate * 4, 0), voice, 2 * sampleRate), 2 * sampleRate, 4 * sampleRate) > .8, "The voice stayed");
    narrate("The harbor sleeps.");
    const auto both = heard(studio, cache, harbor);
    check(film.narration()["narrated"].toBool() && film.scoring()["cleared"].toBool(), "One voice, and no music under it");
    check(both.name == "Harbor (one narrator, without its music).wav" && gone(music, both.pcm) > 10 && both.pcm != calm.pcm, "The shot plays the new voice without the music");
    check(studio.dialogue()->phrase(0, studio.dialogue()->wordCount() - 1) == "The harbor sleeps.", "Captions follow");
    const auto files = filesIn(studio);

    // Each can be taken back without the other.
    film.ownMusic();
    wait(studio);
    const auto told = heard(studio, cache, harbor);
    check(film.narration()["narrated"].toBool() && !film.scoring()["cleared"].toBool() && told.name == "Harbor (one narrator).wav", "The music returns under the new voice");
    film.takeMusicOut();
    wait(studio);
    check(heard(studio, cache, harbor).name == both.name && filesIn(studio) == files, "It leaves again without another listen");
    film.originalVoices();
    wait(studio);
    check(!film.narration()["narrated"].toBool() && film.scoring()["cleared"].toBool() && heard(studio, cache, harbor).name == calm.name, "The first voice returns without the music");
    film.ownMusic();
    wait(studio);
    check(heard(studio, cache, harbor).name == "Harbor.mov", "And the shot is what it was");

    // The other way round: a narrated film loses its music, and a line is recorded again.
    narrate("The harbor sleeps.");
    check(heard(studio, cache, harbor).name == told.name, "Narrated, with its music");
    film.makeScore("Calm", "local");
    wait(studio);
    check(film.scoring()["cleared"].toBool() && film.narration()["narrated"].toBool() && gone(music, heard(studio, cache, harbor).pcm) > 10, "One narrator and one score");
    film.readNarration();
    wait(studio);
    check(film.narration()["lines"].toList().size() == 1 && film.narration()["lines"].toList()[0].toMap()["said"] == "The harbor sleeps.", "Lines are found in the recordings, and never in the score");
    narrate("The harbor sleeps well.");
    check(film.scoring()["cleared"].toBool() && film.narration()["narrated"].toBool() && !film.score().isEmpty() && gone(music, heard(studio, cache, harbor).pcm) > 10,
          "A new reading does not bring the music back");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    mac = media::canLiftMusic();
    return runTests([&] {
        const auto movie = app.arguments()[1], part = app.arguments()[2];
        if (part == "orchestra")
            theOrchestraTakesOver(movie);
        if (part == "service")
            aServicePlaysTheScore(movie);
        if (part == "narrator")
            clearingAndTheNarratorShareAShot(movie);
    });
}

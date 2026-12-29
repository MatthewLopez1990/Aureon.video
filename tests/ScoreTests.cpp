#include "Checks.hpp"
#include "creative/Score.hpp"
#include "creative/LocalMedia.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace aureon;
using namespace aureon::creative;
namespace {
const QByteArray written = R"({"plan":"D minor","title":"Below","about":"A quiet question.","room":0.6,
 "players":[{"instrument":"felt","level":1,"pan":-0.2},{"instrument":"strings","level":0.8,"pan":0.3}],
 "sections":[
  {"name":"Opening","start":0,"bars":4,"beats":4,"parts":[{"player":1,"notes":"1:1 D4,A4 2 5; 1:3.5 F4 1 4; 4:4 Bb3 1 3"}]},
  {"name":"Strike","start":17.5,"bars":6,"beats":3,"parts":[{"player":2,"notes":"1:1 D3,F#4 3 9; 2:1 C2 3 6; nonsense; 99:1 D4 1 5"},{"player":9,"notes":"1:1 D4 1 5"}]}]})";
Commission film() {
    Commission c;
    c.seconds = 40;
    c.scenes = {{0, 8, "A still field at sunrise", "Field"}, {8, 17.5, "A gate swings", "Field"}, {17.5, 40, "The wolf hunts", "Forest"}};
    c.lines = {{20, 24}, {24.4, 26}};
    c.direction = "Hopeful";
    return c;
}
void sectionsLandOnCuts() {
    const auto score = readScore(written, 40);
    check(score.players.size() == 2 && score.sections.size() == 2 && score.sections[0].parts[0].notes.size() == 4,
          "Chords and single notes are read, and what cannot be played is left out");
    const auto& last = score.sections[0].parts[0].notes.back();
    check(last.beat == 15 && last.pitch == 58 && last.length == 1, "A flat, on the last beat of the fourth bar");
    // Four bars of four fill the 17.5 seconds before the second section.
    check(std::abs(tempoOf(score, 0, 40) - 16 * 60 / 17.5) < .001, "The tempo follows the film");
    const auto parts = partsFor(score, 40);
    check(parts.size() == 2 && std::abs(parts[1].tones.front().at - 17.5) < .001, "A new idea lands exactly on its cut");
    check(parts[1].tones.back().pitch >= 48, "A note an instrument cannot reach moves into its range");
    check(parts[0].tones[0].loud < parts[1].tones[0].loud, "Loud and soft are kept");
}
void roughScoresAreRefused() {
    rejects([] { readScore("{}", 40); }, "score");
    auto data = QJsonDocument::fromJson(written).object();
    data["players"] = QJsonArray{QJsonObject{{"instrument", "kazoo"}, {"level", 1}, {"pan", 0}}};
    rejects([&] { readScore(QJsonDocument(data).toJson(), 40); }, "score");
    data = QJsonDocument::fromJson(written).object();
    auto sections = data["sections"].toArray();
    auto late = sections[1].toObject();
    late["start"] = 400;
    sections[1] = late;
    data["sections"] = sections;
    check(readScore(QJsonDocument(data).toJson(), 40).sections.size() == 1, "Music after the end is left out");
}
void scoresCanBeSaved() {
    const auto score = readScore(written, 40);
    const auto again = readScore(writeScore(score), 40);
    check(again.sections[1].parts[0].notes == score.sections[1].parts[0].notes && again.title == "Below" && again.room == .6,
          "A saved score plays the same notes, so it can be revised later");
    QTemporaryDir folder;
    const auto file = folder.filePath("Below.wav"), plain = folder.filePath("plain.wav");
    const QByteArray pcm(40 * sampleRate * 4, 1);
    saveScore(file, pcm, score);
    const auto found = scoreIn(file);
    check(found && writeScore(*found) == writeScore(score), "The notes travel inside the sound file");
    check(media::parseInfo(media::probe(file, false, {})).frames == 40 * 24, "Every other program still plays it, at its own length");
    writeStereo(plain, pcm);
    check(!scoreIn(plain) && !scoreIn(folder.filePath("missing.wav")), "Other sounds are not scores");
}
void aScoreWithoutConnection() {
    const auto c = film();
    const auto score = localScore(c);
    check(score.sections.size() >= 2 && score.players.size() >= 3, "This computer can write a small piece");
    check(std::ranges::any_of(score.sections, [](const auto& s) { return s.start == 17.5; }), "It changes where the place changes");
    for (size_t i = 0; i < score.sections.size(); ++i)
        check(tempoOf(score, i, 40) > 50 && tempoOf(score, i, 40) < 100, "It never rushes to fit");
    check(writeScore(score) == writeScore(localScore(c)), "The same film gets the same music");
    check(writeScore(localScore(c, writeScore(score))) != writeScore(score), "Asking again gives something else");
    auto danger = c;
    danger.scenes.push_back({28, 40, "The bear attacks", "Forest"});
    danger.scenes[2] = {17.5, 28, "A hiker walks", "Forest"};
    const auto tense = localScore(danger);
    const auto strike = std::ranges::find(tense.sections, 28., &ScoreSection::start);
    check(strike != tense.sections.end() && std::ranges::any_of(strike->parts, [&](const ScorePart& p) { return tense.players[size_t(p.player)].instrument == "tremolo"; }),
          "Danger is heard when it arrives");
    const auto pcm = playScore(score, 40);
    check(pcm.size() == 40 * sampleRate * 4 && media::integratedLoudness(pcm, 0, 40 * sampleRate) > -40, "It can be heard");
    Commission brief;
    brief.seconds = 3;
    check(!localScore(brief).sections.empty(), "Even a very short film gets a phrase");
}
void linesAreHeard() {
    const auto keys = underLines(film().lines, Rate(24), 960);
    const auto level = [&](double seconds) {
        const int frame = int(seconds * 24);
        if (frame <= keys.front().frame)
            return keys.front().gain;
        for (size_t i = 1; i < keys.size(); ++i)
            if (frame <= keys[i].frame)
                return std::lerp(keys[i - 1].gain, keys[i].gain, double(frame - keys[i - 1].frame) / (keys[i].frame - keys[i - 1].frame));
        return keys.back().gain;
    };
    check(level(10) == 1 && level(22) < .5 && level(24.2) < .5 && level(38) == 1,
          "Music makes room for a line, stays down through a breath, and returns");
    const auto one = underLines({{10, 14}}, Rate(24), 960);
    check(one.size() == 4 && one[3].frame - one[2].frame >= 48, "Music comes back slowly enough not to be noticed");
    for (size_t i = 1; i < keys.size(); ++i)
        check(keys[i].frame > keys[i - 1].frame && keys[i].frame <= 960, "Volume points stay in order");
    check(underLines({}, Rate(24), 960).empty(), "Nothing dips without a line");
}
void theFilmIsDescribed() {
    const auto text = describeFilm(film(), 7000);
    check(text.contains("17.5") && text.contains("The wolf hunts") && text.contains("20.0–24.0"), "A composer knows every cut and line");
    auto many = film();
    for (int i = 0; i < 60; ++i)
        many.scenes.push_back({40. + i, 41. + i, QString(900, 'x'), "Field"});
    check(describeFilm(many, 7000).size() <= 7000, "A long film still fits in one request");
    const auto claude = askForScore("claude", "id", film());
    const auto astra = askForScore("chatgpt", "id", film(), {}, "frames");
    check(claude.exhibits.isEmpty() && claude.model.isEmpty() && claude.material.size() <= 7500 && astra.exhibits.size() == 1 && !astra.model.isEmpty(),
          "Claude reads the film; Astra also sees it");
    const auto revised = askForScore("claude", "id", film(), written);
    check(revised.exhibits.size() == 1 && revised.exhibits[0].label.contains("D4,A4"), "A revision starts from the notes already written");
    const auto heard = askForScore("chatgpt", "id", film(), written, "frames", "wav");
    check(heard.exhibits.size() == 2 && heard.exhibits[0].wav == "wav" && heard.exhibits[1].image == "frames",
          "Astra hears the film with the score it is asked to change");
    check(askForScore("claude", "id", film(), written, "frames", "wav").exhibits.size() == 1, "Claude is only sent words");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        sectionsLandOnCuts();
        roughScoresAreRefused();
        scoresCanBeSaved();
        aScoreWithoutConnection();
        linesAreHeard();
        theFilmIsDescribed();
    });
}

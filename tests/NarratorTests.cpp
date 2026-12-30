#include "Checks.hpp"
#include "Talker.hpp"
#include "creative/Director.hpp"
#include "creative/Narrator.hpp"
#include "media/ClipAudio.hpp"
#include "media/Sound.hpp"

using namespace aureon;
using namespace aureon::creative;
using media::Moment;
namespace {
constexpr Sample second = sampleRate;
const Rate rate(24);
Source recording(const Id& id, double seconds, bool audioOnly = false) {
    return {id, rate, int(seconds * 24), true, audioOnly};
}
// One word every four tenths of a second.
void say(Transcript& words, double at, const std::string& text) {
    std::istringstream in(text);
    for (std::string word; in >> word; at += .4)
        words.push_back({Sample(at * second), Sample((at + .35) * second), word});
}
struct Film {
    Sequence cut{"film"};
    Speech speech;
    Film() {
        cut.rate = rate;
        cut.clips = {clipFrom("shore", recording("shore", 10), {0, 240}, 0), clipFrom("lamp", recording("lamp", 10), {24, 240}, 240)};
        say(speech["shore"], 1, "The lamp has burned here for a century.");
        say(speech["shore"], 6, "Nobody climbs the stairs now.");
        say(speech["lamp"], .1, "Unheard words.");
        say(speech["lamp"], 3, "Except on nights like this.");
    }
};
void linesAreFound() {
    Film f;
    auto lines = linesIn(f.cut, f.speech);
    check(lines.size() == 3 && lines[0].text == "The lamp has burned here for a century." && lines[1].text == "Nobody climbs the stairs now." &&
              lines[2].text == "Except on nights like this.",
          "A pause ends a line, and words outside the cut are left out");
    check(lines[0].source == "shore" && lines[0].at.first < second && lines[0].at.first > second * 8 / 10 &&
              lines[0].at.end > Sample(4.15 * second) && lines[0].at.end < 5 * second,
          "A line has a little room around its words");
    check(lines[2].frames.first == 240 - 24 + 72 && lines[2].frames.end > lines[2].frames.first + 40, "A line knows where the cut says it");
    // The same film with its shots the other way round, one of them split inside a line.
    f.cut.clips = {clipFrom("lamp", recording("lamp", 10), {24, 240}, 0), clipFrom("a", recording("shore", 10), {0, 50}, 216),
                   clipFrom("b", recording("shore", 10), {50, 240}, 266)};
    lines = linesIn(f.cut, f.speech);
    check(lines.size() == 3 && lines[0].source == "lamp" && lines[1].text.startsWith("The lamp has burned"), "A split does not break a line");
    // Words the editor took out of the middle are not said again.
    f.cut.clips[1].sound->range = {0, 45};
    f.cut.clips[2].sound->range = {64, 240};
    lines = linesIn(f.cut, f.speech);
    check(lines.size() == 4 && lines[1].text == "The lamp" && lines[2].text == "here for a century." && lines[1].at.end <= lines[2].at.first,
          "A cut inside a line leaves the words on each side");
    f.cut.clips[1].mix.gain = f.cut.clips[2].mix.gain = 0;
    check(linesIn(f.cut, f.speech).size() == 1, "A muted shot says nothing");
}
void longSpeechesHaveSentences() {
    Film f;
    f.speech.clear();
    std::string text;
    for (int i = 0; i < 4; ++i)
        text += "This sentence has exactly ten words in it for you. ";
    f.cut.clips = {clipFrom("talk", recording("talk", 60), {0, 1440}, 0)};
    say(f.speech["talk"], 1, text);
    const auto lines = linesIn(f.cut, f.speech);
    check(lines.size() == 2 && lines[0].text.count("sentence") == 2 && lines[1].text.endsWith("for you."), "A long speech is said a few sentences at a time");
    check(lines[0].at.end <= lines[1].at.first, "Lines never overlap");
    f.speech.clear();
    std::string endless;
    for (int i = 0; i < 120; ++i)
        endless += "on ";
    say(f.speech["talk"], 1, endless);
    for (const auto& line : linesIn(f.cut, f.speech))
        check(line.at.size() <= 21 * second, "Even a speech without a full stop is said in parts");
}
void voicesAreToldApart() {
    check(voicesOf({100, 104, 190, 98, 140}, {3, 4, 6, 3, 5}) == std::vector<int>({0, 0, 1, 0, 2}),
          "The voice that speaks longest is the narrator");
    check(voicesOf({112, 138, 182}, {4, 1.5, 1.2}) == std::vector<int>({0, 0, 1}), "A few words can be higher than the voice they belong to");
    check(voicesOf({100, 0, 200}, {2, 9, 3}) == std::vector<int>({1, -1, 0}), "A line with no clear pitch belongs to nobody");
    check(voicesOf({}, {}).empty(), "A silent film has no voices");
}
void aSampleIsOneClearVoice() {
    const auto sample = voiceSample({talk(4, 110, .05), talk(5, 110, .3), talk(9, 110, .1), talk(9, 110, .1)});
    const double seconds = double(sample.size()) / 4 / second;
    check(seconds > 10 && seconds <= 15, "A sample holds enough to learn a voice from");
    check(std::abs(levelOf(sample, 0, 4 * second) - levelOf(sample, 5 * second, 9 * second)) < 2, "Its parts are equally loud");
    rejects([] { voiceSample({talk(2, 110)}); }, "seconds");
}
void linesFitTheirMoment() {
    const Moment line{10 * second, 14 * second}, room{8 * second, 15 * second};
    auto fit = fitLine(line, room, 3 * second);
    check(fit.at == line.first && fit.speed == 100 && !fit.over, "A shorter line starts where the old one did");
    fit = fitLine(line, room, 5 * second);
    check(fit.at == line.first && fit.speed == 100, "A longer one may use the quiet after it");
    fit = fitLine(line, room, 5 * second + second / 4);
    check(fit.at == line.first - second / 4 && fit.speed == 100 && !fit.over, "Then it starts a moment early");
    fit = fitLine(line, room, 6 * second);
    check(fit.speed > 100 && fit.speed <= 120 && fit.at + 6 * second * 100 / fit.speed <= room.end && !fit.over, "Then it is said a little faster");
    fit = fitLine(line, room, 12 * second);
    check(fit.speed == 120 && fit.at == room.first && fit.over, "What still does not fit is reported");
}
void roomsStopAtNeighbours() {
    Film f;
    f.cut.clips[0].sound->range = {12, 200};
    auto lines = linesIn(f.cut, f.speech);
    auto room = roomFor(f.cut, lines, 0, 0);
    check(room.first == second / 2 && room.end <= lines[1].at.first && room.end > lines[0].at.end, "Up to the next line");
    room = roomFor(f.cut, lines, 1, 5 * second);
    check(room.first > 5 * second && room.first < 6 * second && room.end < 200 * 2000 && room.end > 199 * 2000 - 4000,
          "From the line before it to where the shot is cut");
    f.cut.clips[0].sound->range = {12, 220};
    f.cut.clips[0].mix.fadeOut = 6;
    check(roomFor(f.cut, lines, 1, 0).end == 214 * 2000, "A fade is no place for words");
    f.cut.clips[0].mix.fadeOut = 60;
    check(roomFor(f.cut, lines, 1, 0).end == lines[1].at.end, "Unless the old line was said there");
    // The next shot is heard early, and somebody speaks in it.
    f.cut.clips[0].mix.fadeOut = 0;
    f.cut.clips[0].sound->range = {12, 240};
    f.cut.clips[1].sound = Part{{24, 240}, 150, 1};
    lines = linesIn(f.cut, f.speech);
    check(lines[2].source == "lamp" && lines[1].frames.end < lines[2].frames.first, "Another shot speaks soon after");
    room = roomFor(f.cut, lines, 1, 0);
    check(room.end > lines[1].at.end && rate.sampleAt(lines[2].frames.first + 12) > room.end, "Never over a line of another shot");
    room = roomFor(f.cut, lines, 2, 0);
    check(room.first < lines[2].at.first && room.first + rate.sampleAt(150 - 24) > rate.sampleAt(lines[1].frames.end), "Nor over the one before");
    Film fast;
    fast.cut.clips[0].speed = 200;
    fast.cut.clips[0].sound->range = {0, 120};
    lines = linesIn(fast.cut, fast.speech);
    check(roomFor(fast.cut, lines, 1, 0).end > 9 * second, "Speed counts");
}
// What a shot sounds like in the film.
QByteArray played(QByteArray pcm, const Mix& mix) {
    media::ClipAudio audio(mix, rate, 0);
    for (Sample i = 0; i < pcm.size() / 4; ++i) {
        const auto gain = audio.gain(i);
        for (int c = 0; c < 2; ++c) {
            auto* at = pcm.data() + i * 4 + c * 2;
            qToLittleEndian(qint16(std::lround(qFromLittleEndian<qint16>(at) * gain)), at);
        }
    }
    return pcm;
}
int farthest(const QByteArray& a, const QByteArray& b) {
    int most = 0;
    for (qsizetype i = 0; i + 1 < a.size(); i += 2)
        most = std::max(most, std::abs(qFromLittleEndian<qint16>(a.constData() + i) - qFromLittleEndian<qint16>(b.constData() + i)));
    return most;
}
void theEditHidesNoWords() {
    // The edit turns this shot down before and after its line, and over a click between two sentences.
    auto shot = clipFrom("shore", recording("shore", 10), {0, 240}, 0);
    shot.mix.volume = {{0, .04}, {20, .04}, {23, .8}, {60, .8}, {63, 0}, {70, 0}, {73, .8}, {150, .8}, {153, .04}, {240, .04}};
    const auto place = wind(10, .05);
    const std::vector<NewLine> longer{{{second, 6 * second}, QByteArray(6 * second * 4, 0), {second * 3 / 4, 100}}};
    auto kept = place;
    const auto mix = openedFor(shot, rate, longer, kept);
    for (int frame = 18; frame <= 162; ++frame)
        check(std::abs(volumeAt(mix.volume, frame) - .8) < 1e-9, "The new line is never turned down");
    check(volumeAt(mix.volume, 10) == .04 && volumeAt(mix.volume, 170) == .04 && volumeAt(mix.volume, 240) == .04, "The rest of the shot is");
    check(farthest(played(kept, mix), played(place, shot.mix)) <= 2, "Everything behind the voice sounds as it did");
    Sequence cut{"film"};
    cut.clips = {shot};
    cut.clips[0].mix = mix;
    validateSequence(cut);
    // A line that is not here, or a shot that plays evenly, needs nothing.
    kept = place;
    const std::vector<NewLine> elsewhere{{{12 * second, 14 * second}, QByteArray(second * 4, 0), {12 * second, 100}}};
    check(openedFor(shot, rate, elsewhere, kept).volume == shot.mix.volume && kept == place, "Only shots that say the line change");
    shot.mix.volume.clear();
    check(openedFor(shot, rate, longer, kept).volume.empty() && kept == place, "An even shot stays even");
    // At twice the speed the same sound passes in half the frames.
    shot.speed = 200;
    shot.sound->range = {0, 120};
    shot.mix.volume = {{0, 1}, {30, 1}, {33, .1}, {36, 1}};
    const auto quick = openedFor(shot, rate, longer, kept);
    check(volumeAt(quick.volume, 33) == 1 && levelOf(kept, second * 27 / 10, second * 28 / 10) < levelOf(place, second * 27 / 10, second * 28 / 10) - 12,
          "Speed counts here too");
}
void theNewVoiceTakesThePlaceOfTheOld() {
    const auto place = wind(8), old = talk(3, 190, .25);
    const auto scene = mixed(place, old, 2 * second), lifted = mixed(QByteArray(place.size(), 0), old, 2 * second);
    auto fresh = QByteArray(second * 2, 0) + talk(2, 100, .1) + QByteArray(second * 2, 0); // Half a second of quiet around it.
    fresh = trimmed(fresh);
    check(std::abs(double(fresh.size()) / 4 / second - 2) < .1, "Quiet around a new line is trimmed");
    const double loud = media::integratedLoudness(old, 0, 3 * second);
    const auto empty = media::withoutVoice(scene, lifted, {{2 * second, 5 * second}});
    const auto result = revoiced(empty, {{{2 * second, 5 * second}, fresh, {2 * second, 100}, loud}});
    check(result.size() == scene.size(), "The recording keeps its length");
    check(std::abs(media::pitchOf(result) - 100) < 4, "Only the new voice is heard");
    check(std::abs(media::integratedLoudness(result, 2 * second, 4 * second) - loud) < 1.5, "As loud as it should be");
    check(std::abs(levelOf(result, 4 * second + 4800, 5 * second) - levelOf(place, 0, second)) < 3, "Then the place goes on");
    const auto quick = revoiced(empty, {{{2 * second, 5 * second}, fresh, {2 * second, 120}, loud}});
    check(levelOf(quick, 2 * second + second * 17 / 10, 4 * second) < levelOf(result, 2 * second + second * 17 / 10, 4 * second) - 10,
          "A faster line ends sooner");
}
void wordsKeepTheirTime() {
    const Moment place{second, 5 * second};
    Transcript heard;
    say(heard, 1.2, "except on knights like this");
    auto words = wordsFor("Except on nights like this.", place, heard);
    check(words.size() == 5 && words[2].text == "nights" && words[2].start == heard[2].start && words[4].text == "this.", "Heard times, written words");
    words = wordsFor("Except on nights like this one.", place, heard);
    check(words.size() == 6 && words.front().start == place.first && words.back().end == place.end && words[1].start == words[0].end,
          "Without a match the words share the time between them");
    check(says("Except on nights like this.", heard) && !says("Except on the calmest of evenings.", heard) && !says("Except on nights like this.", {}),
          "A line that came out wrong is noticed");
}
void theCutTakesTheNewSound() {
    Film f;
    f.cut.clips[1].mix.eq = {2, -1, 0};
    f.cut.clips[1].mix.volume = {{0, 1}, {9, .5}};
    auto apart = clipFrom("apart", recording("shore", 10), {0, 48}, 480, -1, 2);
    f.cut.clips.push_back(apart);
    const auto shore = recording("new shore", 11, true), lamp = recording("new lamp", 11, true);
    Narration n;
    n.originals = {{"new shore", "shore"}, {"new lamp", "lamp"}};
    const auto& originals = n.originals;
    const auto before = f.cut;
    for (auto& clip : f.cut.clips) {
        auto& [was, now] = n.tones[clip.id];
        was = toneOf(clip.mix);
        clip.mix.eq = {};
        clip.mix.volume = {{0, 1}};
        now = toneOf(clip.mix);
        playSound(clip, clip.source.id == "shore" ? shore : lamp);
    }
    check(f.cut.clips[0].soundSource == shore && f.cut.clips[0].source.id == "shore" && f.cut.clips[2].source == shore && !f.cut.clips[2].soundSource,
          "Shots keep their picture, and separate sound changes too");
    const auto edits = changesBetween(before, f.cut);
    check(edits.size() == 3 && std::get<Replace>(edits[1]).value == f.cut.clips[1] && changesBetween(f.cut, f.cut).empty(), "Only what changed is edited");
    // Edits like Quick Edit know a sound by its recording.
    auto split = f.cut;
    split.clips[0].sound.reset();
    split.clips[0].soundSource.reset();
    split.clips[2].sound->at = 0;
    split.clips[2].mix.gain = .5;
    const auto joined = rejoined(split, originals);
    check(joined.clips.size() == 2 && joined.clips[0].soundSource == shore && joined.clips[0].sound->range.end == 48 && joined.clips[0].mix.gain == .5,
          "A separated new voice returns to its shot");
    check(rejoined(before, originals) == before, "Other sound stays where it is");
    const std::map<Id, Source> recordings{{"shore", before.clips[0].source}, {"lamp", before.clips[1].source}};
    check(restored(f.cut, n, recordings) == before, "The original voices come back exactly, with their volume and tone");
    f.cut.clips[1].mix.volume = {{0, .7}};
    f.cut.clips[1].mix.gain = .9;
    const auto mine = restored(f.cut, n, recordings).clips[1];
    check(mine.mix.volume == f.cut.clips[1].mix.volume && mine.mix.gain == .9 && mine.mix.eq == before.clips[1].mix.eq && !mine.soundSource, "What was changed since then stays");
    check(restored(f.cut, n, {}) == f.cut, "Without its recording a new voice stays");
}
void musicFollowsTheNewLines() {
    Film f;
    auto music = clipFrom("music", recording("score", 20, true), {0, 456}, 0, -1, 3);
    auto speech = f.speech;
    speech["shore"].clear();
    say(speech["shore"], 2.2, "The lamp has burned here for a century.");
    const auto before = linesSaid(f.cut, f.speech), after = linesSaid(f.cut, speech);
    check(before.size() == 3 && after.size() == 2 && std::abs(after[0].first - 2.2) < .05, "Moments in the film, in seconds");
    music.mix.volume = underLines(before, rate, 456);
    f.cut.clips.push_back(music);
    Narration n;
    auto cut = f.cut;
    moveMusic(cut, before, after, n.tones);
    check(cut.clips[2].mix.volume == underLines(after, rate, 456) && cut.clips[0] == f.cut.clips[0], "Music makes room where the new lines are");
    check(restored(cut, n, {}) == f.cut, "And where the old ones were when they return");
    cut = f.cut;
    cut.audio[3].locked = true;
    const auto locked = cut;
    moveMusic(cut, before, after, n.tones);
    check(cut == locked, "A locked track stays as it is");
    f.cut.clips[2].mix.volume[1].gain = .2;
    cut = f.cut;
    moveMusic(cut, before, after, n.tones);
    check(cut == f.cut, "Volume set by hand stays");
}
void aNarrationIsRemembered() {
    Narration n;
    n.route = "fal.narrator";
    n.voice = QString(64, 'a');
    n.cut = "film";
    n.waiting = true;
    n.speaker = {"lamp", {5, 90}, "Again?", "Again?"};
    n.lines = {{"shore", {100, 9000}, "The lamp burns.", "The lamp “burns”.", false, {3, 40}, "Listen."}, {"lamp", {5, 90}, "Again?", "Again!", true, {9, 12}}};
    n.originals = {{"new shore", "shore"}};
    n.tones = {{"shot", {{{{0, 1}, {12, .25}}, {1, 0, -2}}, {{{0, 1}}, {}}}}};
    const auto back = readNarration(writeNarration(n));
    check(back.route == n.route && back.voice == n.voice && back.cut == "film" && back.waiting && back.speaker == n.speaker && back.lines == n.lines && back.originals == n.originals && back.tones == n.tones,
          "Everything returns after a restart");
    check(readNarration({}).lines.empty() && readNarration("broken").originals.empty(), "A damaged note never keeps a film from opening");
    // What was changed in the list stays changed when the film is heard again.
    std::vector<Line> found{{"shore", {110, 9100}, "The lamp burns.", "The lamp burns."}, {"lamp", {6, 95}, "Again.", "Again."}};
    keepChoices(found, back);
    check(found[0].text == "The lamp “burns”." && !found[0].wanted && found[0].note == "Listen." && found[1].text == "Again.", "Edited text is kept until the transcript itself changes");
}
} // namespace
int main() {
    return runTests([] {
        linesAreFound();
        longSpeechesHaveSentences();
        voicesAreToldApart();
        aSampleIsOneClearVoice();
        linesFitTheirMoment();
        roomsStopAtNeighbours();
        theEditHidesNoWords();
        theNewVoiceTakesThePlaceOfTheOld();
        wordsKeepTheirTime();
        theCutTakesTheNewSound();
        musicFollowsTheNewLines();
        aNarrationIsRemembered();
    });
}

#include "Checks.hpp"
#include "media/Rhythm.hpp"
#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

using namespace aureon;
using namespace aureon::media;
namespace {
const Rate film(24), video(30000, 1001), smooth(60000, 1001);

// A made-up soundtrack: short clicks, noise and tones placed at exact times.
class Soundtrack {
  public:
    explicit Soundtrack(double seconds) : pcm(qsizetype(seconds * sampleRate) * 4, '\0') {}
    void click(double at, double level = .6, double hz = 1500) {
        sound(at, .03, level, [&, w = 2 * std::numbers::pi * hz / sampleRate](int i) {
            return std::cos(w * i) * std::exp(-i / 240.);
        });
    }
    void kick(double at, double level = .7) {
        sound(at, .15, level, [](int i) {
            return std::sin(2 * std::numbers::pi * 60 * i / sampleRate) * std::exp(-i / 2000.);
        });
    }
    void hiss(double at, double length, double level, double attack = .001) {
        std::uniform_real_distribution<> any(-1, 1);
        const double rise = attack * sampleRate, total = length * sampleRate;
        sound(at, length, level,
              [&](int i) { return any(random) * std::min({1., (i + 1) / rise, (total - i) / 480}); });
    }
    void tone(double at, double length, double level, double hz) {
        sound(at, length, level,
              [&](int i) { return std::sin(2 * std::numbers::pi * hz * i / sampleRate); });
    }
    // Syllables: uneven lengths, gaps, loudness and softness, with pauses between phrases.
    void speech(double from, double to, unsigned seed, double loud = 1) {
        random.seed(seed);
        std::uniform_real_distribution<> part(0, 1);
        for (double at = from; at < to - .4;) {
            const double length = .07 + .2 * part(random);
            hiss(at, length, loud * (.08 + .4 * part(random)), .005 + .04 * part(random));
            tone(at, length, loud * .1 * part(random), 110 + 60 * part(random));
            at += length + .02 + .14 * part(random) + (part(random) < .14 ? .3 + .8 * part(random) : 0);
        }
    }
    std::vector<double> clicks(double from, double to, double bpm, double level = .6) {
        std::vector<double> times;
        for (int i = 0; from + i * 60 / bpm < to - 1e-9; ++i) {
            times.push_back(from + i * 60 / bpm);
            click(times.back(), level);
        }
        return times;
    }
    Rhythm hear(Rate rate = film, const Work& work = {}) const {
        return analyzeRhythm(pcm, rate, 0, rate.frameAt(pcm.size() / 4), work);
    }
    QByteArray pcm;

  private:
    template <class Wave> void sound(double at, double length, double level, Wave wave) {
        auto* samples = reinterpret_cast<qint16*>(pcm.data());
        const auto first = std::llround(at * sampleRate), size = pcm.size() / 4;
        for (int i = 0; i < length * sampleRate && first + i < size; ++i)
            for (int c = 0; c < 2; ++c) {
                auto& out = samples[(first + i) * 2 + c];
                out = qint16(std::clamp(out + 32767 * level * wave(i), -32768., 32767.));
            }
    }
    std::mt19937 random{7};
};

int nearest(double seconds, Rate rate) {
    return int(std::lround(seconds * rate.fps()));
}
bool ordered(const std::vector<int>& frames, int start, int end) {
    return std::ranges::adjacent_find(frames, std::greater_equal{}) == frames.end() &&
           (frames.empty() || (frames.front() >= start && frames.back() < end));
}
// Every expected moment is reported within the tolerance, and nothing else is.
void matches(const std::vector<int>& found, const std::vector<double>& times, Rate rate, int tolerance,
             const std::string& reason, std::source_location where = std::source_location::current()) {
    std::string detail =
        reason + ": found " + std::to_string(found.size()) + " of " + std::to_string(times.size());
    check(found.size() == times.size(), detail, where);
    for (size_t i = 0; i < times.size(); ++i)
        // Attacks are placed to the millisecond, so a time midway between frames may go to either.
        check(std::abs(found[i] - times[i] * rate.fps()) <= tolerance + .5 + .001 * rate.fps(),
              detail + ", moved at " + std::to_string(times[i]) + "s to frame " +
                  std::to_string(found[i]),
              where);
}
void nearBpm(const Rhythm& rhythm, double bpm, double tolerance = .003,
             std::source_location where = std::source_location::current()) {
    check(std::abs(rhythm.bpm - bpm) <= bpm * tolerance,
          "Expected " + std::to_string(bpm) + " BPM, heard " + std::to_string(rhythm.bpm), where);
    check(rhythm.confidence > .5 && rhythm.confidence <= 1,
          "Confidence " + std::to_string(rhythm.confidence), where);
}
void noBeat(const Rhythm& rhythm, const std::string& reason,
            std::source_location where = std::source_location::current()) {
    check(rhythm.beats.empty() && rhythm.bpm == 0 && rhythm.confidence == 0,
          reason + ": heard " + std::to_string(rhythm.bpm) + " BPM at " +
              std::to_string(rhythm.confidence),
          where);
}

void tempos() {
    for (const double bpm : {56., 60., 87.5, 120., 128., 174., 200.}) {
        Soundtrack track(31);
        const auto times = track.clicks(.4, 30.5, bpm);
        for (const auto rate : {film, Rate(24000, 1001), Rate(25), video, smooth, Rate(120)}) {
            const auto rhythm = track.hear(rate);
            nearBpm(rhythm, bpm);
            matches(rhythm.beats, times, rate, 0, "Beats at " + std::to_string(bpm));
            matches(rhythm.accents, times, rate, 0, "Accents at " + std::to_string(bpm));
        }
    }
}
void patterns() {
    Soundtrack band(40);
    std::vector<double> beats;
    band.hiss(0, 40, .004);
    for (int i = 0; 1.1 + i / 3. < 39; ++i) { // 90 BPM with eighth-note hats.
        const double at = 1.1 + i / 3.;
        band.hiss(at, .03, .06);
        if (i % 2)
            continue;
        beats.push_back(at);
        i % 4 ? band.hiss(at, .12, .5) : band.kick(at);
    }
    const auto groove = band.hear(video);
    nearBpm(groove, 90);
    matches(groove.beats, beats, video, 1, "A groove follows its kick and snare");

    Soundtrack busy(40); // 100 BPM with bass notes between most beats.
    std::vector<double> slow;
    for (int i = 0; .7 + i * .6 < 39; ++i) {
        const double at = .7 + i * .6, between = at + .3;
        slow.push_back(at);
        i % 2 ? busy.hiss(at, .12, .35) : busy.kick(at, .6);
        busy.hiss(at, .02, .05);
        busy.hiss(between, .02, .05);
        if (i % 3)
            busy.tone(between, .25, .2, 55);
    }
    const auto unhurried = busy.hear();
    nearBpm(unhurried, 100);
    matches(unhurried.beats, slow, film, 1, "Notes between beats do not double the tempo");

    Soundtrack gaps(40);
    std::vector<double> grid;
    for (int i = 0; i < 69; ++i) {
        grid.push_back(2 + i * .5);
        if (i % 8 != 5 && i != 34 && i != 35)
            gaps.click(grid.back());
    }
    const auto carried = gaps.hear();
    nearBpm(carried, 120);
    matches(carried.beats, grid, film, 1, "The grid carries through missing beats");

    Soundtrack played(40);
    std::mt19937 random(3);
    std::normal_distribution<> loose(0, .008);
    std::vector<double> human;
    for (int i = 0; i < 69; ++i) {
        human.push_back(1 + i * 60 / 110. + loose(random));
        played.click(human.back());
    }
    const auto live = played.hear();
    nearBpm(live, 110, .01);
    matches(live.beats, human, film, 1, "Loose playing keeps its beats");

    Soundtrack faster(60);
    std::vector<double> rising;
    for (double at = 1; at < 59; at += 60 / (100 + at / 3)) {
        rising.push_back(at);
        faster.click(at);
    }
    matches(faster.hear().beats, rising, film, 1, "Follow a gradual tempo change");

    Soundtrack paused(60);
    auto halves = paused.clicks(1, 20, 120);
    for (const auto at : paused.clicks(29, 59, 120))
        halves.push_back(at);
    matches(paused.hear().beats, halves, film, 1, "A long pause has no beats");

    Soundtrack songs(80);
    auto both = songs.clicks(1, 41, 100);
    for (const auto at : songs.clicks(44, 79, 140))
        both.push_back(at);
    const auto medley = songs.hear();
    for (const auto at : both)
        check(std::ranges::any_of(medley.beats,
                                  [&](int f) { return std::abs(f - nearest(at, film)) <= 1; }),
              "Follow a tempo change at " + std::to_string(at));
    check(medley.beats.size() <= both.size() + 8, "Two songs do not add stray beats");
    check(medley.bpm > 99 && medley.bpm < 141, "Report a tempo that was heard");
}
void leadIns() {
    Soundtrack quiet(40);
    const auto times = quiet.clicks(9.37, 39, 120);
    matches(quiet.hear().beats, times, film, 0, "Silence before the music has no beats");

    Soundtrack slam(40);
    slam.click(5);
    const auto later = slam.clicks(8, 39, 120);
    matches(slam.hear().beats, later, film, 0, "One hit before the music is not its first beat");

    Soundtrack talk(60);
    talk.speech(.5, 20, 11);
    const auto music = talk.clicks(20.25, 59, 118);
    const auto rhythm = talk.hear();
    nearBpm(rhythm, 118, .01);
    check(rhythm.beats.front() > nearest(16, film), "Talking before the music has no beats");
    for (const auto at : music)
        check(std::ranges::binary_search(rhythm.beats, nearest(at, film)), "Music after talk is kept");

    // A voice over the music hides some hits. The beats still found are true ones.
    Soundtrack narrated(60);
    narrated.speech(.2, 59, 1, .8);
    std::vector<double> under;
    for (int i = 0; 1 + i * 60 / 104. < 59; ++i) {
        under.push_back(1 + i * 60 / 104.);
        i % 2 ? narrated.hiss(under.back(), .12, .5) : narrated.kick(under.back());
    }
    const auto spoken = narrated.hear();
    nearBpm(spoken, 104);
    int kept = 0;
    for (const auto at : under)
        kept += std::ranges::any_of(spoken.beats,
                                    [&](int f) { return std::abs(f - nearest(at, film)) <= 1; });
    check(kept > std::ssize(under) * .9 && spoken.beats.size() < under.size() * 1.05,
          "Music carries through talk: " + std::to_string(kept) + " true of " +
              std::to_string(spoken.beats.size()));

    Soundtrack ending(60);
    const auto played = ending.clicks(.5, 30, 96);
    matches(ending.hear().beats, played, film, 0, "Beats stop with the music");
}
void unsteady() {
    noBeat(Soundtrack(20).hear(), "Silence");
    check(Soundtrack(20).hear().accents.empty(), "Silence has no accents");
    Soundtrack hum(20);
    hum.tone(0, 20, .4, 50);
    noBeat(hum.hear(), "A steady hum");
    check(hum.hear().accents.size() <= 1, "A hum has only its start");
    for (const double level : {.0002, .02, .5}) {
        Soundtrack noise(60);
        noise.hiss(0, 60, level);
        const auto rhythm = noise.hear();
        noBeat(rhythm, "Steady noise");
        check(rhythm.accents.size() <= 1, "Noise has only its start");
    }
    for (unsigned seed = 1; seed <= 80; ++seed)
        for (const double seconds : {6., 9., 30.}) {
            Soundtrack talk(seconds);
            talk.speech(.3, seconds, seed);
            const auto rhythm = talk.hear();
            noBeat(rhythm, "Speech " + std::to_string(seed) + " for " + std::to_string(seconds));
            check(rhythm.accents.size() > seconds / 2, "Speech still has accents");
        }
    std::mt19937 random(9);
    std::exponential_distribution<> gap(3);
    for (int i = 0; i < 20; ++i) {
        Soundtrack scattered(20);
        for (double at = .2; at < 19.8; at += .09 + gap(random))
            scattered.click(at, .4);
        noBeat(scattered.hear(), "Scattered clicks " + std::to_string(i));
    }
    Soundtrack few(10);
    few.clicks(2, 3.6, 120);
    noBeat(few.hear(), "Four hits are not yet a beat");
    check(few.hear().accents.size() == 4, "Four hits are accents");
}
void accents() {
    Soundtrack track(20);
    track.hiss(0, 20, .01);
    const std::vector<double> times{1.03, 2.81, 3.3, 5.77, 9.12, 9.41, 13.6, 17.05};
    for (const auto at : times)
        track.click(at, .5);
    for (const auto at : {2.1, 7.4, 11.3})
        track.click(at, .02); // Barely above the noise.
    const auto rhythm = track.hear(smooth);
    noBeat(rhythm, "Scattered hits");
    matches(rhythm.accents, times, smooth, 1, "Only clear hits are accents");

    // Sound on one side, or opposite on each side, is still heard.
    Soundtrack sides(6);
    sides.clicks(1, 5, 60);
    auto* samples = reinterpret_cast<qint16*>(sides.pcm.data());
    for (qsizetype i = 0; i < sides.pcm.size() / 4; ++i)
        samples[i * 2 + 1] = -samples[i * 2];
    check(sides.hear().accents.size() == 4, "Opposite channels do not cancel");

    Soundtrack first(3);
    first.click(0);
    check(first.hear().accents == std::vector{0}, "A hit on the first sample is an accent");
}
void ranges() {
    Soundtrack track(60);
    track.clicks(.25, 60, 125);
    const auto all = track.hear(video);
    const int start = 611, end = 1203;
    const auto part = analyzeRhythm(track.pcm, video, start, end, {});
    const auto within = [&](const std::vector<int>& frames) {
        return std::vector(std::ranges::lower_bound(frames, start),
                           std::ranges::lower_bound(frames, end));
    };
    check(ordered(part.beats, start, end) && ordered(part.accents, start, end), "Stay in the range");
    check(part.beats == within(all.beats) && part.accents == within(all.accents),
          "A range hears the same absolute frames");
    nearBpm(part, 125);
    check(analyzeRhythm(track.pcm, video, 0, 45, {}).beats ==
              std::vector(all.beats.begin(), std::ranges::lower_bound(all.beats, 45)),
          "A short range hears the music around it");
    const int beat = part.beats.at(3);
    check(analyzeRhythm(track.pcm, video, beat, beat + 1, {}).beats == std::vector{beat} &&
              analyzeRhythm(track.pcm, video, beat - 3, beat, {}).beats.empty(),
          "Start is inclusive and end is exclusive");
    // Sound outside the range is context, never a result.
    Soundtrack before(40);
    before.clicks(0, 20, 120);
    const auto after = analyzeRhythm(before.pcm, film, 24 * 21, 24 * 40, {});
    noBeat(after, "Silence after the music");
    check(after.accents.empty(), "No accents after the music");

    const auto empty = analyzeRhythm(track.pcm, video, 30, 30, {});
    noBeat(empty, "An empty range");
    check(empty.accents.empty(), "An empty range has no accents");
    const auto last = video.frameAt(track.pcm.size() / 4);
    const auto hear = [&](int from, int to) { analyzeRhythm(track.pcm, video, from, to, {}); };
    rejects([&] { hear(-1, 10); }, "range");
    rejects([&] { hear(10, 9); }, "range");
    rejects([&] { hear(0, last + 1); }, "range");
    rejects([&] { hear(0, std::numeric_limits<int>::max()); }, "range");
    rejects([&] { analyzeRhythm({}, video, 0, 1, {}); }, "range");
    rejects([&] { analyzeRhythm(track.pcm.chopped(1), video, 0, 10, {}); }, "incomplete");

    // At one frame a second, several hits share a frame.
    const auto slow = track.hear(Rate(1));
    check(slow.beats.size() == 60 && ordered(slow.beats, 0, 60), "Shared frames are reported once");
}
void stopping() {
    Soundtrack track(120);
    track.clicks(0, 120, 120);
    Work early;
    early.cancel();
    rejects([&] { track.hear(film, early); }, "cancelled");
    for (const int stop : {1, 50, 90}) {
        Work later;
        later.progress = [&](int percent) {
            if (percent >= stop)
                later.cancel();
        };
        rejects([&] { track.hear(film, later); }, "cancelled");
    }
    int last = -1;
    Work watched;
    watched.progress = [&](int percent) {
        check(percent > last && percent <= 100, "Progress only moves forward");
        last = percent;
    };
    track.hear(film, watched);
    check(last == 100, "Progress completes");
}
void longFilm() {
    Soundtrack track(12 * 60);
    const auto times = track.clicks(3.21, 12 * 60 - 1, 123.4);
    const auto rhythm = track.hear(video);
    nearBpm(rhythm, 123.4, .0002);
    matches(rhythm.beats, times, video, 0, "A long film never drifts");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    int failed = 0;
    for (const auto test : {tempos, patterns, leadIns, unsteady, accents, ranges, stopping, longFilm})
        failed += runTests(test);
    return failed;
}

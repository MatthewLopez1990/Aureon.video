#include "Checks.hpp"
#include "media/Orchestra.hpp"
#include "media/Sound.hpp"
#include <QCoreApplication>
#include <QtEndian>
#include <cmath>
#include <numbers>

using namespace aureon;
using namespace aureon::media;
namespace {
double at(const QByteArray& pcm, Sample i, int channel = 0) {
    return qFromLittleEndian<qint16>(pcm.constData() + i * 4 + channel * 2) / 32768.;
}
double rms(const QByteArray& pcm, double from, double to) {
    double sum = 0;
    const Sample a = Sample(from * sampleRate), b = Sample(to * sampleRate);
    for (Sample i = a; i < b; ++i)
        sum += at(pcm, i) * at(pcm, i) + at(pcm, i, 1) * at(pcm, i, 1);
    return std::sqrt(sum / double(2 * (b - a)));
}
// How much of one frequency there is.
double strength(const QByteArray& pcm, double hz, double from, double to) {
    double re = 0, im = 0;
    const Sample a = Sample(from * sampleRate), b = Sample(to * sampleRate);
    for (Sample i = a; i < b; ++i) {
        const double w = .5 - .5 * std::cos(2 * std::numbers::pi * double(i - a) / double(b - a));
        const double p = 2 * std::numbers::pi * hz * double(i) / sampleRate;
        re += w * (at(pcm, i) + at(pcm, i, 1)) * std::cos(p);
        im += w * (at(pcm, i) + at(pcm, i, 1)) * std::sin(p);
    }
    return std::hypot(re, im) / double(b - a);
}
double hertz(double pitch) { return 440 * std::pow(2, (pitch - 69) / 12); }
void everyInstrumentPlaysInTune() {
    for (const auto& instrument : instruments()) {
        const int pitch = (instrument.low + instrument.high) / 2;
        const auto pcm = perform({{instrument.id, {{.2, 2, double(pitch), .6}}}}, 4, .3);
        check(pcm.size() == 4 * sampleRate * 4, "A performance lasts exactly as long as asked");
        double peak = 0;
        for (Sample i = 0; i < pcm.size() / 4; ++i)
            peak = std::max(peak, std::abs(at(pcm, i)));
        check(peak > .02, instrument.id.toStdString() + " can be heard");
        check(rms(pcm, 0, .15) < .0005, instrument.id.toStdString() + " waits for its note");
        check(std::abs(at(pcm, 4 * sampleRate - 1)) < .02, instrument.id.toStdString() + " ends without a click");
        const bool noise = instrument.id == "swell" || instrument.id == "drum" || instrument.id == "tick";
        if (!noise)
            check(strength(pcm, hertz(pitch), .3, 1.9) > 2 * strength(pcm, hertz(pitch + 1), .3, 1.9) &&
                      strength(pcm, hertz(pitch), .3, 1.9) > 2 * strength(pcm, hertz(pitch - 1), .3, 1.9),
                  instrument.id.toStdString() + " is in tune");
    }
}
void loudnessAndPlace() {
    const auto play = [](double loud, double pan) { return perform({{"piano", {{0, 1, 60, loud}}, 1, pan}}, 2, 0); };
    check(rms(play(.9, 0), 0, 1) > 1.6 * rms(play(.3, 0), 0, 1), "A stronger note is louder");
    const auto left = play(.6, -1);
    double l = 0, r = 0;
    for (Sample i = 0; i < sampleRate; ++i)
        l += std::abs(at(left, i)), r += std::abs(at(left, i, 1));
    check(l > 2 * r, "Players sit where they are placed");
}
void aFullOrchestraNeverClips() {
    std::vector<Player> all;
    for (const auto& instrument : instruments()) {
        Player p{instrument.id, {}};
        for (int i = 0; i < 12; ++i)
            p.tones.push_back({i * .25, 1, double(instrument.low + i % 3 * 4), 1});
        all.push_back(p);
    }
    const auto pcm = perform(all, 4, .6);
    int hot = 0;
    for (Sample i = 0; i < pcm.size() / 4; ++i)
        hot += std::abs(at(pcm, i)) > .98;
    check(hot == 0, "The loudest moment keeps its shape");
    check(pcm == perform(all, 4, .6), "The same notes always sound the same");
    Work work;
    work.cancel();
    rejects([&] { perform(all, 4, .6, work); }, "ancel");
    rejects([] { perform({{"kazoo", {{0, 1, 60, .5}}}}, 2, .3); }, "kazoo");
}
void aHallRingsOn() {
    const auto tail = [](double room) { return rms(perform({{"pluck", {{0, .2, 72, .8}}}}, 5, room), 3, 4); };
    check(tail(.8) > 3 * tail(0), "A larger room rings longer");
}
void repeatedNotesDiffer() {
    const auto pcm = perform({{"pluck", {{0, .4, 72, .6}, {1, .4, 72, .6}, {2, .4, 72, .6}}}}, 3, 0);
    // The second overtone against the first tells one recording from another.
    const auto color = [&](double from) { return strength(pcm, hertz(84), from + .03, from + .4) / strength(pcm, hertz(72), from + .03, from + .4); };
    check(std::abs(color(1) / color(0) - 1) > .1 && std::abs(color(2) / color(1) - 1) > .1, "A repeated note is never the same recording twice");
}
void longNotesAreHeld() {
    const auto pcm = perform({{"cello", {{0, 14, 50, .6}}}}, 15, 0);
    double least = 1, most = 0;
    for (double t = 1; t < 13.5; t += .25) {
        const double level = rms(pcm, t, t + .25);
        least = std::min(least, level);
        most = std::max(most, level);
    }
    check(least > .3 * most, "A note longer than its recording never sags or stops");
}
void accentsStayInTheMusic() {
    // A hard, low piano note after soft strings, as at the turn of a story.
    const auto pcm = perform({{"strings", {{0, 7.8, 62, .35}}}, {"piano", {{4, 2, 36, 1}, {4, 2, 48, 1}}}}, 9, .5);
    const auto level = [&](double from, double to) {
        return integratedLoudness(pcm, Sample(from * sampleRate), Sample(to * sampleRate));
    };
    const double jump = level(4, 4.6) - level(2, 3.8);
    check(jump > 2 && jump < 9, "An accent stands out without making anyone jump: " + std::to_string(jump));
    const auto held = perform({{"strings", {{0, 6, 62, .6}}}}, 6, .5);
    check(rms(held, 5.5, 5.7) < .6 * rms(held, 3, 4) && rms(held, 5.9, 6) < .1 * rms(held, 3, 4),
          "Music that reaches the end of the film fades instead of stopping");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        everyInstrumentPlaysInTune();
        loudnessAndPlace();
        aFullOrchestraNeverClips();
        aHallRingsOn();
        longNotesAreHeld();
        repeatedNotesDiffer();
        accentsStayInTheMusic();
    });
}

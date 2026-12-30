#include "Checks.hpp"
#include "Talker.hpp"
#include "media/Voice.hpp"

using namespace aureon;
using namespace aureon::media;
namespace {
constexpr Sample second = sampleRate;
void pitchIsHeard() {
    for (double hz : {94., 116., 197., 240.}) {
        const auto alone = pitchOf(talk(3, hz)), outside = pitchOf(mixed(wind(3), talk(3, hz)));
        check(std::abs(alone - hz) < hz * .02, "The pitch of a voice is measured");
        check(std::abs(outside - hz) < hz * .03, "Wind around a voice does not change its pitch");
    }
    check(pitchOf(wind(2)) == 0 && pitchOf(QByteArray(second * 4, 0)) == 0 && pitchOf({}) == 0,
          "Wind and silence have no pitch");
}
void voiceLeavesTheScene() {
    const auto place = wind(8), voice = talk(3, 120, .25);
    const auto scene = mixed(place, voice, 2 * second);
    // A lifted voice is never perfect: a little quieter here, with some wind in it.
    const auto lifted = mixed(mixed(QByteArray(8 * second * 4, 0), talk(3, 120, .23), 2 * second), wind(8, .001, 9));
    const auto left = withoutVoice(scene, lifted, {{2 * second, 5 * second}});
    check(left.size() == scene.size(), "The scene keeps its length");
    check(left.left((2 * second - 4800) * 4) == scene.left((2 * second - 4800) * 4) &&
              left.mid((5 * second + 4800) * 4) == scene.mid((5 * second + 4800) * 4),
          "Sound away from the voice is untouched");
    QByteArray under(8 * second * 4, 0);
    under = mixed(under, voice, 2 * second);
    check(likeness(left, under, 2 * second + 4800, 5 * second - 4800) < .06, "Nothing of the voice can be heard");
    const double quiet = levelOf(place, 0, 2 * second);
    for (Sample at = 2 * second + 4800; at + second / 2 < 5 * second; at += second / 2)
        check(std::abs(levelOf(left, at, at + second / 2) - quiet) < 2.5, "The wind goes on at the level it had");
    check(withoutVoice(scene, lifted, {}) == scene, "No line changes nothing");
    check(withoutVoice(scene, lifted, {{2 * second, 5 * second}}) == left, "The same scene always comes out the same");
    rejects([&] { withoutVoice(scene, lifted.left(400), {{0, second}}); }, "voice");
    Work stopped;
    stopped.cancel();
    rejects([&] { withoutVoice(scene, lifted, {{0, second}}, stopped); }, "cancel");
}
void voiceIsAllThereIs() {
    // Someone talks from the first moment to the last, so there is no quiet part to learn the place from.
    const auto scene = mixed(wind(4), talk(4, 120, .25));
    const auto left = withoutVoice(scene, talk(4, 120, .25), {{0, 4 * second}});
    check(likeness(left, talk(4, 120, .25), 4800, 4 * second - 4800) < .08, "The voice still leaves");
    check(levelOf(left, second, 3 * second) > levelOf(wind(4), second, 3 * second) - 6, "The place is not silenced");
}
void macLiftsVoices() {
    if (!canLiftVoices())
        return rejects([] { liftVoice(talk(1, 120), {}); }, "macOS");
    const auto still = liftVoice(QByteArray(2 * second * 4, 0), {});
    check(still.size() == 2 * second * 4 && levelOf(still, 0, 2 * second) < -80, "Silence stays silent");
    const auto air = wind(6, .03);
    const auto found = liftVoice(mixed(air, talk(3, 120, .25), 2 * second), {});
    check(found.size() == air.size(), "A lifted voice is as long as its recording");
    for (auto [from, to] : {std::pair{second, 2 * second - 4800}, {5 * second + 9600, 6 * second}})
        check(levelOf(found, from, to) < levelOf(air, from, to) - 15, "Wind before and after a voice is left out");
    const auto alone = mixed(QByteArray(air.size(), 0), talk(3, 120, .25), 2 * second);
    check(likeness(found, alone, 2 * second, 5 * second) > .6, "The voice comes out exactly where it was");
    Work stopped;
    stopped.cancel();
    rejects([&] { liftVoice(air, stopped); }, "cancel");
}
void aLineEndsWhereItsVoiceDoes() {
    // A breath before the first word, and an ending that dies away after the last.
    const QByteArray quiet(second * 8 * 4, 0);
    auto voice = mixed(quiet, talk(2, 110, .3), 2 * second);
    check(wholeLine(voice, {2 * second, 4 * second}, {0, 8 * second}) == Moment{2 * second, 4 * second}, "A line with quiet around it stays as it is");
    voice = mixed(voice, talk(.3, 110, .01), second * 17 / 10);
    voice = mixed(voice, talk(.6, 110, .02), second * 41 / 10);
    const auto whole = wholeLine(voice, {2 * second, 4 * second}, {0, 8 * second});
    check(whole.first <= second * 18 / 10 && whole.first >= second * 16 / 10 && whole.end >= second * 45 / 10 && whole.end <= second * 48 / 10,
          "All of the voice belongs to its line");
    const auto kept = wholeLine(voice, {2 * second, 4 * second}, {second * 19 / 10, second * 42 / 10});
    check(kept == Moment{second * 19 / 10, second * 42 / 10}, "But never a part of the next one");
    voice = mixed(voice, talk(2, 110, .3), 5 * second);
    check(wholeLine(voice, {2 * second, 4 * second}, {0, 8 * second}).end <= 5 * second + 4800, "Someone who goes on talking is not swallowed");
    check(wholeLine(quiet, {second, 2 * second}, {0, 8 * second}) == Moment{second, 2 * second}, "Silence has no voice");
}
} // namespace
int main() {
    return runTests([] {
        pitchIsHeard();
        voiceLeavesTheScene();
        voiceIsAllThereIs();
        aLineEndsWhereItsVoiceDoes();
        macLiftsVoices();
    });
}

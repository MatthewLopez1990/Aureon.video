#include "Checks.hpp"
#include "Players.hpp"
#include "media/Music.hpp"
#include <QCoreApplication>

using namespace aureon;
using namespace aureon::media;
namespace {
constexpr Sample second = sampleRate;
QByteArray silence(double seconds) { return QByteArray(Sample(seconds * second) * 4, 0); }
QByteArray louder(QByteArray pcm, double gain) {
    for (qsizetype i = 0; i < pcm.size(); i += 2)
        qToLittleEndian(qint16(std::clamp(std::lround(gain * qFromLittleEndian<qint16>(pcm.constData() + i)), -32768L, 32767L)), pcm.data() + i);
    return pcm;
}
template <class Wave> QByteArray written(double seconds, Wave wave) {
    QByteArray pcm = silence(seconds);
    for (qsizetype i = 0; i < pcm.size(); i += 4) {
        const auto value = qint16(std::clamp(std::lround(32767 * wave(double(i / 4) / sampleRate)), -32767L, 32767L));
        qToLittleEndian(value, pcm.data() + i);
        qToLittleEndian(value, pcm.data() + i + 2);
    }
    return pcm;
}
QByteArray held(double seconds, double hz, double loud, double from = 0) {
    return written(seconds, [=](double t) { return t < from ? 0 : loud * std::sin(2 * std::numbers::pi * hz * t); });
}
// Hiss above, or a rumble below.
QByteArray rush(double seconds, double loud, bool low) {
    std::minstd_rand random(5);
    double slow = 0, slower = 0;
    return written(seconds, [&](double) {
        const double white = double(random()) / double(std::minstd_rand::max()) * 2 - 1;
        slow += .012 * (white - slow);
        slower += .012 * (slow - slower);
        return loud * (low ? 30 * slower : white - slow);
    });
}
double whole(const QByteArray& pcm) { return levelOf(pcm, 0, pcm.size() / 4); }
void notesLeaveAndThePlaceStays() {
    const auto place = wind(8, .03), music = tune(8);
    const auto scene = mixed(place, music);
    // What the ear takes for music always has much of the place in it.
    const auto lifted = mixed(music, louder(place, .7));
    const auto left = withoutMusic(scene, lifted);
    check(left.size() == scene.size(), "The recording keeps its length");
    check(gone(music, scene) < 1 && gone(music, left) > 16, "The tune is gone");
    for (Sample at = second / 2; at + second <= 8 * second; at += second)
        check(std::abs(levelOf(left, at, at + second) - levelOf(place, at, at + second)) < 2, "The wind goes on at the level it had");
    check(likeness(left, place, second, 7 * second) > .75, "It is still the same wind");
    check(withoutMusic(scene, lifted) == left, "The same scene always comes out the same");
}
void quietNotesLeaveToo() {
    // How much of a note is gone when it plays in a place along with other music.
    const auto left = [](const QByteArray& note, const QByteArray& others, const QByteArray& place) {
        const auto music = mixed(others, note);
        const auto after = withoutMusic(mixed(place, music), mixed(music, louder(place, .7)));
        check(std::abs(whole(after) - whole(place)) < 1, "The place stays");
        return gone(note, after);
    };
    check(left(held(8, 1577, .004), tune(8, .2), rush(8, .06, false)) > 12, "The high ring of a piano leaves the hiss of leaves");
    check(left(held(8, 176, .03), tune(8, .2), rush(8, .1, true)) > 12, "A low note leaves the rumble under water");
    check(left(held(10, 294, .012, 6), mixed(silence(10), tune(5, .3)), wind(10, .03)) > 12, "The last note leaves after the others have stopped");
    check(left(held(8, 294, .006), mixed(held(8, 270, .06), held(8, 318, .06)), wind(8, .03)) > 12, "A quiet note leaves from between loud ones");
}
void placesWithoutMusicStayExactlyAsTheyAre() {
    const auto place = wind(6, .03);
    check(withoutMusic(place, louder(place, .8)) == place, "Wind that sounds like music to the ear is not touched");
    check(withoutMusic(place, silence(6)) == place, "Nothing to take out changes nothing");
    const auto far = mixed(place, tune(6, .001));
    check(withoutMusic(far, mixed(tune(6, .001), louder(place, .5))) == far, "Music nobody can hear is left alone");
    check(withoutMusic({}, {}).isEmpty(), "No sound is no sound");
}
void talkingIsLeftAlone() {
    const auto scene = mixed(mixed(wind(8, .02), tune(8)), talk(4, 120, .2), 2 * second);
    const auto left = withoutMusic(scene, tune(8));
    const auto alone = mixed(silence(8), talk(4, 120, .2), 2 * second);
    check(std::abs(gone(alone, left)) < .2 && gone(tune(8), left) > 16, "A voice the ear left out of the music stays as it was");
}
void answersToItsUser() {
    rejects([] { withoutMusic(wind(2), wind(1)); }, "music");
    Work stopped;
    stopped.cancel();
    rejects([&] { withoutMusic(wind(2), tune(2), stopped); }, "cancel");
}
void macHearsMusic() {
    if (!canLiftMusic())
        return rejects([] { liftMusic(wind(1), {}); }, "Mac");
    const auto place = wind(9, .03), music = tune(9);
    const auto scene = mixed(place, music);
    int told = 0;
    Work work;
    work.progress = [&](int percent) { check(percent >= told && percent <= 100, "Progress moves forward"); told = percent; };
    const auto lifted = liftMusic(scene, work);
    check(told > 0 && lifted.size() == scene.size(), "Lifted music is as long as its recording");
    check(likeness(lifted, music, second, 8 * second) > .85, "It holds the tune, exactly in time");
    const auto left = withoutMusic(scene, lifted);
    check(gone(music, left) > 14, "The tune leaves the scene");
    check(std::abs(whole(left) - whole(place)) < 2, "The wind stays");
    check(withoutMusic(place, liftMusic(place, {})) == place, "A place without music is returned as it was");
    const auto stems = splitMusic(scene, {});
    check(gone(music, stems.effects) > 14 && likeness(stems.music, music, second, 8 * second) > .9 && mixed(stems.effects, stems.music) == scene, "Two stems hold the tune and the rest");
    const auto still = liftMusic(silence(2), {});
    check(still.size() == 2 * second * 4 && whole(still) < -80, "Silence stays silent");
    check(liftMusic({}, {}).isEmpty(), "No sound has no music");
    Work stopped;
    stopped.cancel();
    rejects([&] { liftMusic(scene, stopped); }, "cancel");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        notesLeaveAndThePlaceStays();
        quietNotesLeaveToo();
        placesWithoutMusicStayExactlyAsTheyAre();
        talkingIsLeftAlone();
        answersToItsUser();
        macHearsMusic();
    });
}

#include "Checks.hpp"
#include "apps/desktop/PlaybackClock.hpp"
#include "apps/desktop/Transport.hpp"
#include "storage/Project.hpp"
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <thread>

using namespace aureon;
using namespace aureon::desktop;

namespace {
int number(const QImage& frame) {
    check(!frame.isNull(), "Viewer has picture");
    int value = 0;
    for (int i = 0; i < 8; ++i)
        value = value * 2 + (frame.pixelColor(1084 + 20 * i, 674).green() > 170);
    return value;
}

template <typename Predicate> void awaitState(Predicate p, const char* message) {
    check(QTest::qWaitFor(p, 3000), message);
}

// Heavy footage asks for the next frame before the last one is ready. The viewer must still move.
void slowFrames(media::PreviewPtr preview) {
    FrameReader reader;
    int shown = 0;
    QObject::connect(&reader, &FrameReader::ready, [&] { ++shown; });
    std::atomic_bool playing = true;
    std::thread clock([&] {
        while (playing) {
            ++reader.newest;
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
    });
    for (int frame = 0; frame < 60; ++frame)
        reader.decode(reader.newest, preview, frame, false);
    playing = false;
    clock.join();
    check(shown > 20, "Playback shows late frames instead of none");
    shown = 0;
    reader.oldest = ++reader.newest;
    reader.decode(reader.newest - 1, preview, 100, false);
    check(shown == 0, "A seek discards older requests");
}
void pauseAtWord(const Plan& plan, media::PreviewPtr preview) {
    auto quiet = std::make_shared<media::Preview>(*preview);
    quiet->pcm = QByteArray(preview->pcm.size(), 0);
    Transport words;
    words.setClip(plan, quiet);
    bool stopped = false, usedOutput = false;
    QObject::connect(&words, &Transport::moved, [&] {
        if (!stopped && words.position() >= 6) {
            usedOutput = words.audible();
            stopped = true;
            words.seek(6);
        }
    });
    words.toggle();
    awaitState([&] { return stopped; }, "Reach the end of selected speech");
    QTest::qWait(100);
    std::cout << "Pause during " << (usedOutput ? "audio" : "fallback") << " tick" << std::endl;
    check(!words.playing() && !words.audible() && words.position() == 6,
          "Seeking inside a playhead notification must leave transport paused");
    QSignalSpy clock(&words, &Transport::clockObserved);
    QSignalSpy completed(&words, &Transport::rangeFinished);
    words.playRange(10, 22);
    check(words.playingRange() && words.position() == 10, "Start audition at the chosen word");
    awaitState([&] { return !words.playing() && words.presented() == plan.frames.first + 21; },
               "Hold the end of the last word");
    check(completed.size() == 1 && !words.playingRange() && !clock.empty() &&
              clock.last().last().toBool() &&
              clock.last().at(1).toLongLong() == plan.source.rate.sampleAt(plan.frames.first + 22),
          "The audio buffer ends at the exclusive out frame, including the source trim");
    words.setMuted(true);
    words.playRange(191, 192);
    check(words.position() == 191, "The last frame is a valid one-frame audition");
    awaitState([&] { return !words.playing() && words.position() == 191; },
               "One frame plays through the silent clock");
    words.playRange(7, 7);
    check(!words.playing() && words.position() == 191, "An empty audition leaves the playhead alone");
    words.playRange(10, 40);
    words.pause();
    check(completed.size() == 2, "Pausing a range cannot trigger a loop restart");
    words.playRange(4, 19);
    words.setMuted(false);
    check(words.playingRange(), "Turning sound on keeps the out point");
    awaitState([&] { return !words.playing() && words.position() == 18; },
               "The new output clock still honors the range");
    words.toggle();
    awaitState([&] { return words.position() > 24; }, "Ordinary playback leaves the audition range");
    words.pause();
}
void playback(const QString& input) {
    QTemporaryDir dir;
    auto project = Project::create(dir.path() + "/play.aureon", "Play");
    media::Engine engine(dir.path() + "/cache");
    auto clip = engine.ingest(project->folder(), input, Origin::Link);
    auto plan = compile(
        applyEdits(Sequence("test"), Edits{Insert{"shot", clip.file.source}, Trim{"shot", {24, 216}}}));
    slowFrames(clip.preview);
    pauseAtWord(plan, clip.preview);
    Transport player;
    player.setClip(plan, clip.preview);
    awaitState([&] { return player.presented() == 24; }, "First frame honors trim in");
    check(player.position() == 0 && number(player.picture()) == 24 && !player.playing(),
          "Seek to start while paused");
    for (int n = 0; n < 1000; ++n)
        player.seek(n % 192);
    player.seek(105);
    awaitState([&] { return player.presented() == 129; }, "Discard obsolete seeks");
    check(number(player.picture()) == 129 && player.position() == 105, "Newest seek wins");
    player.previewSource(230);
    awaitState([&] { return player.presented() == 230; }, "Edge preview beyond existing out");
    check(player.position() == 105, "Trim preview does not move committed playhead");
    // A clip's own frame can have the same number as the frame under the playhead.
    player.seek(105);
    awaitState([&] { return player.presented() == 129; }, "Back at the playhead");
    auto other = std::make_shared<media::Preview>(*clip.preview);
    QSignalSpy shown(&player, &Transport::pictureChanged);
    player.previewFrom(other, 129);
    awaitState([&] { return shown.count() == 1; }, "Another picture is showing");
    check(player.presented() == -1, "A visiting picture is not a frame of the cut");
    player.seek(105);
    awaitState([&] { return player.presented() == 129; }, "The cut returns after a preview");
    player.step(-1);
    awaitState([&] { return player.presented() == 128; }, "Previous frame");
    player.seek(-100);
    check(player.position() == 0, "Clamp negative seeks");
    player.toggle();
    awaitState([&] { return player.position() >= 17; }, "Play real frames with audio clock");
    std::cout << "Clock " << (player.audible() ? "audio" : "monotonic fallback") << " at frame "
              << player.position() << std::endl;
    player.toggle();
    const int paused = player.position();
    QTest::qWait(160);
    check(!player.playing() && player.position() == paused && number(player.picture()) == 24 + paused,
          "Paused picture is stable");
    player.setMuted(true);
    player.seek(187);
    player.toggle();
    awaitState([&] { return !player.playing() && player.presented() == 215; },
               "End holds the last visible frame");
    check(number(player.picture()) == 215 && player.position() == 191,
          "Picture cannot leak beyond out point");
    player.toggle();
    awaitState([&] { return player.playing() && player.position() > 1 && player.position() < 24; },
               "Restart from head");
    // J/K/L shuttle forward (1x -> 2x -> 4x), reverse (-1x -> -2x), and stop (K).
    player.shuttle(0);
    player.seek(40);
    player.shuttle(1);
    check(player.playing() && player.rate() == 1.0, "L starts forward shuttle at 1x");
    player.shuttle(1);
    check(player.rate() == 2.0, "Second L shifts shuttle to 2x");
    awaitState([&] { return player.position() > 48; }, "2x forward shuttle advances playhead");
    player.shuttle(1);
    check(player.rate() == 4.0, "Third L shifts shuttle to 4x");
    player.shuttle(-1);
    check(player.rate() == -1.0, "J flips shuttle to -1x reverse");
    const int revStart = player.position();
    awaitState([&] { return player.position() <= revStart - 6; },
               "Reverse shuttle moves playhead backward");
    player.shuttle(-1);
    check(player.rate() == -2.0, "Second J shifts reverse shuttle to -2x");
    player.shuttle(0);
    check(!player.playing() && player.rate() == 1.0, "K stops shuttle and resets rate");
    player.clear();
    QTest::qWait(100);
    check(!player.playing() && player.picture().isNull() && player.presented() == -1,
          "Close discards late decode");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { playback(app.arguments().at(1)); });
}

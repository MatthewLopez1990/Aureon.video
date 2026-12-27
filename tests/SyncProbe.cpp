#include "Checks.hpp"
#include "apps/desktop/Transport.hpp"
#include "media/Composition.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <QTimer>
#include <cmath>
using namespace aureon;
using namespace aureon::desktop;
namespace {
void probe(const QString& file, int seconds) {
    check(seconds >= 1 && seconds <= 1800, "Use a test duration of 1 to 1800 seconds");
    QTemporaryDir temp;
    media::Engine engine(temp.filePath("proxies"));
    auto source = engine.ingest(temp.path(), file, Origin::Link);
    const Rate rate(30000, 1001);
    check(source.file.source.rate == rate && source.file.source.hasAudio,
          "Use 30000/1001 test material with sound");
    auto count = int(1LL * seconds * rate.numerator() / rate.denominator());
    Sequence seq("sync");
    seq.rate = rate;
    const auto& src = source.file.source;
    for (int offset = 0; offset < count; offset += src.frames) {
        auto item =
            clipFrom(std::to_string(offset), src, {0, std::min(count - offset, src.frames)}, offset);
        item.mix.gain = 0; // Drive the real output clock without emitting test tones.
        seq.clips.push_back(item);
    }
    auto preview =
        media::compose({temp.path(), seq, {{src.id, source.file}}}, {{src.id, source.preview}});
    check(preview->pcm.size() == rate.sampleAt(count) * 4, "Program sample length");
    Transport player;
    player.setClip(compile(seq), preview);
    check(QTest::qWaitFor([&] { return player.presented() == 0; }, 4000), "Preview ready");
    int last = -1, distinct = 0, lostAudio = 0, underruns = 0, errors = 0, callbacks = 0;
    qint64 priorSample = -1, lastTime = 0, firstDelta = 0, drift = 0, worst = 0;
    bool audio = false, done = false;
    QObject::connect(&player, &Transport::pictureChanged, &player, [&] {
        if (player.presented() > last) {
            last = player.presented();
            ++distinct;
        }
    });
    QObject::connect(
        &player, &Transport::clockObserved, &player,
        [&](int frame, qint64 sample, qint64 wallMicroseconds, int starved, bool hardware, bool ended) {
            if (hardware)
                audio = true;
            if (!hardware && audio)
                ++lostAudio;
            if (sample < priorSample || sample < rate.sampleAt(frame) ||
                (!ended && sample >= rate.sampleAt(frame + 1)) || (ended && frame != count - 1))
                ++errors;
            const auto delta = wallMicroseconds - (sample * 1000000 + sampleRate / 2) / sampleRate;
            if (!callbacks)
                firstDelta = delta;
            drift = delta - firstDelta;
            worst = std::max(worst, std::abs(drift));
            lastTime = wallMicroseconds;
            priorSample = sample;
            underruns = starved;
            done = ended;
            ++callbacks;
            if (callbacks == 1 || callbacks % 1800 == 0 || ended)
                QTextStream(stdout) << "frame=" << frame << " sample=" << sample
                                    << " wall_us=" << lastTime << " device=" << hardware
                                    << " wall_minus_audio_us=" << drift << " peak_us=" << worst
                                    << " underruns=" << starved << " incorrect_frame=" << errors
                                    << Qt::endl;
        });
    QTextStream(stdout) << "TEST 30000/1001, " << count << " frames, " << rate.sampleAt(count)
                        << " stereo samples at 48 kHz" << Qt::endl;
    last = 0;
    distinct = 1;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &player, [] { QCoreApplication::exit(3); });
    watchdog.start((seconds + 60) * 1000);
    QObject::connect(&player, &Transport::stateChanged, &player, [&] {
        if (!player.playing())
            QTimer::singleShot(160, &player, [] { QCoreApplication::quit(); });
    });
    player.toggle();
    check(QCoreApplication::exec() == 0 && done && last == count - 1, "Held final frame");
    QTextStream(stdout) << "RESULT " << distinct << "/" << count
                        << " preview frames delivered, callbacks=" << callbacks
                        << " elapsed_us=" << lastTime << " clock_audio=" << audio
                        << " lost_audio=" << lostAudio << " underruns=" << underruns
                        << " wrong_frame=" << errors << " drift_us=" << drift
                        << " maximum_clock_delta_us=" << worst << Qt::endl;
    check(!errors && !lostAudio && !underruns, "Continuous timing with correct delivered frames");
    if (seconds > 10)
        check(audio, "A hardware clock is required for the long check");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        check(app.arguments().size() == 3, "Pass a 30000/1001 movie and seconds");
        probe(app.arguments().at(1), app.arguments().at(2).toInt());
    });
}

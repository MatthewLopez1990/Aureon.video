#include "Checks.hpp"
#include "media/Codec.hpp"
#include "media/Composition.hpp"
#include "media/Extension.hpp"
#include "media/Graphics.hpp"
#include "media/Repair.hpp"
#include "media/Sound.hpp"
#include "storage/Project.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <numbers>
#include <thread>

using namespace aureon;
using namespace aureon::media;
namespace {
int marker(const QImage& frame) {
    check(frame.size() == QSize(1280, 720), "Render at the original resolution");
    int value = 0;
    for (int bit = 0; bit < 8; ++bit)
        value = value * 2 + (frame.pixelColor(1084 + 20 * bit, 674).green() > 170);
    return value;
}
int sample(const QByteArray& data, int pos, int channel = 0) {
    check(pos * 4 + 4 <= data.size(), "Stereo sample available");
    return qFromLittleEndian<qint16>(data.constData() + 4 * pos + channel * 2);
}
QColor gradeRamp(const Look& look, int level) {
    const auto clip = clipFrom("strip", Source{"frame", Rate(), 1, false}, {0, 1}, 0, 0, -1);
    auto seq = applyEdits(Sequence("ramp"), Edits{Place{clip}, AdjustLook{"strip", look}});
    const auto frame = Compositor(seq, {256, 8}).frame(0, [](const Clip&, int) {
        QImage ramp(256, 8, QImage::Format_RGB32);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 256; ++x)
                ramp.setPixel(x, y, qRgb(x, x, x));
        return ramp;
    });
    return frame.pixelColor(level, 4);
}
void separateMusic() {
    QByteArray data(sampleRate * 4, Qt::Uninitialized);
    for (int i = 0; i < sampleRate; ++i) {
        int tone = qRound(6000 * std::sin(i * 2 * std::numbers::pi * 440 / sampleRate));
        for (int c = 0; c < 2; ++c)
            qToLittleEndian(qint16((c ? -tone : tone) + (i == 24000 ? 16000 : 0)),
                            data.data() + 4 * i + 2 * c);
    }
    const auto stems = splitSound(data, {});
    check(stems.music.size() == data.size() && stems.effects.size() == data.size(), "Stem timing");
    long long residual = 0;
    for (int i = 0; i < sampleRate; ++i)
        for (int c = 0; c < 2; ++c) {
            const int fx = sample(stems.effects, i, c);
            check(sample(stems.music, i, c) + fx == sample(data, i, c),
                  "Unity reconstruction on both channels");
            if (i > 5000 && i < 18000)
                residual += std::abs(fx);
        }
    check(residual < 26000LL * 450 && sample(stems.effects, 24000) > 12000,
          "A sustained note goes to Music while a sharp impact stays on Effects");
    Work cancelled;
    cancelled.cancel();
    rejects([&] { splitSound(data, cancelled); }, "cancel");
}
void toneControls() {
    Look look;
    check(gradeRamp(look, 65) == QColor(65, 65, 65), "An untouched frame stays neutral");
    look.tones.shadows = .8;
    check(gradeRamp(look, 64).red() > 78 && gradeRamp(look, 192).red() == 192,
          "Shadows lift dark tones only");
    look.tones.highlights = -.75;
    check(gradeRamp(look, 192).red() < 180 && gradeRamp(look, 64).red() > 78,
          "Separate highlight rolloff");
    look.tones.blacks = .6;
    look.tones.whites = -.6;
    check(gradeRamp(look, 0).red() > 10 && gradeRamp(look, 255).red() < 245,
          "Black and white endpoints");
    look.tones.tint = .6;
    auto magenta = gradeRamp(look, 128);
    check(magenta.red() == magenta.blue() && magenta.red() > magenta.green(), "Magenta tint");
    look.tones.tint = -.6;
    auto green = gradeRamp(look, 128);
    check(green.green() > green.red() && green.green() > green.blue(), "Green tint");
    Look mono;
    mono.saturation = 0;
    mono.warmth = 0.5;
    auto gray = gradeRamp(mono, 128);
    check(gray.red() == gray.green() && gray.green() == gray.blue(),
          "Zero saturation renders neutral monochrome");
    look.tones.shadows = 1.1;
    rejects([&] { gradeRamp(look, 64); }, "color");
}
void testMedia(const QString& path) {
    toneControls();
    auto part = clipFrom("mix", Source{"file", Rate(), 24, true}, {0, 24});
    QByteArray tone(48000 * 4, 0);
    for (int i = 0; i < 48000; ++i)
        qToLittleEndian(qint16(8000), tone.data() + 4 * i);
    const auto read = [&](const Id&) { return tone; };
    auto test = applyEdits(Sequence("audio"), Edits{Place{part}});
    auto original = audioSignature(test);
    part.mix.volume = {{0, 1}, {12, 0}, {20, 2}};
    test = applyEdits(test, Edits{AdjustSound{"mix", part.mix}});
    auto shaped = mixSamples(test, read, {});
    check(sample(shaped, 12000) == 4000 && sample(shaped, 24000) == 0 &&
              sample(shaped, 44000) == 16000 && audioSignature(test) != original,
          "Volume automation interpolates, mutes, boosts and invalidates cached sound");
    auto split = applyEdits(test, Edits{Split{"mix", 6, "right"}});
    check(mixSamples(split, read, {}) == shaped, "Splitting a ramp preserves the sound");
    original = audioSignature(test);
    part.mix.eq = {-6, 0, 0};
    test = applyEdits(test, Edits{AdjustSound{"mix", part.mix}});
    check(sample(mixSamples(test, read, {}), 44000) < 8400 && audioSignature(test) != original,
          "Bass cut attenuates low frequencies and invalidates cached sound");
    part.look.graphic.title = "Arrival";
    part.look.graphic.animation = 2;
    part.look.graphic.edge = 5;
    auto animated = Compositor(applyEdits(test, Edits{AdjustLook{"mix", part.look}}), {640, 360});
    auto black = [](const Clip&, int) {
        QImage i(640, 360, QImage::Format_RGB32);
        i.fill(Qt::black);
        return i;
    };
    check(animated.frame(0, black) == animated.frame(23, black) &&
              animated.frame(3, black) != animated.frame(12, black) &&
              animated.frame(0, black) != animated.frame(12, black),
          "Graphics move independently over still footage");
    QByteArray sine(48000 * 4, 0);
    for (int i = 0; i < 48000; ++i) {
        auto value = qint16(3277 * std::sin(2 * std::numbers::pi * i / 48.));
        for (int channel = 0; channel < 2; ++channel)
            qToLittleEndian(value, sine.data() + i * 4 + 2 * channel);
    }
    check(std::abs(momentary(sine, 0, 48000) + 20) < .2 && momentary(tone, 0, 48000) < -80,
          "400 ms K-weighting meters a stereo 1 kHz tone and rejects DC");
    GraphicLayer layer;
    layer.span = {3, 17};
    layer.kind = 1;
    layer.x = layer.y = .5;
    auto crossing = applyEdits(split, Edits{SetLayers{{layer}}});
    Compositor over(crossing, {640, 360});
    check(over.frame(2, black) == over.frame(17, black) &&
              over.frame(5, black) == over.frame(8, black) &&
              over.frame(5, black) != over.frame(2, black),
          "Independent timed layer crosses a cut");
    part.mix.bypass = true;
    test = applyEdits(test, Edits{AdjustSound{"mix", part.mix}});
    check(mixSamples(test, read, {}) == shaped, "Bypass restores source EQ");
    auto limited = applyEdits(test, Edits{SetLimiter{true}});
    QByteArray loud(48000 * 4, 0);
    for (int i = 0; i < 48000; ++i)
        qToLittleEndian(qint16(31000), loud.data() + 4 * i);
    check(sample(mixSamples(limited, [&](const Id&) { return loud; }, {}), 44000) < 30000,
          "Master limiter protects peaks");
    QTemporaryDir temp;
    check(temp.isValid(), "Scratch area");
    auto project = Project::create(temp.path() + "/story.aureon", "Story");
    Engine engine(temp.path() + "/cache");
    auto video = engine.ingest(project->folder(), path, Origin::Copy);
    const auto source = video.file.source;
    auto seq = applyEdits(Sequence("original"), Edits{Place{clipFrom("a", source, {0, 48})},
                                                      Place{clipFrom("b", source, {48, 168}, 48)},
                                                      Place{clipFrom("c", source, {168, 192}, 168)}});
    Timeline timeline{project->folder(), seq, {{source.id, video.file}}};
    PreviewMap previews{{source.id, video.preview}};
    auto composed = compose(timeline, previews);
    check(composed->frameCount() == 192 && composed->pcm == video.preview->pcm.left(384000 * 4),
          "Compile adjacent audio without gaps or overlap");
    for (int frame : {0, 47, 48, 167, 168, 191})
        check(marker(composed->frame(frame)) == frame, "Proxy correspondence");
    auto receipt = engine.renderCut(timeline, temp.path() + "/stitched.mov");
    check(receipt.frames == 192 && receipt.samples == 384000, "Program length");
#ifdef __APPLE__
    check(QProcess::execute(QCoreApplication::applicationDirPath() + "/verify_movie",
                            {receipt.destination, "0", "192"}) == 0,
          "Independent verification across every splice");
#endif
    auto music = temp.path() + "/cue.wav";
    check(QProcess::execute(FFMPEG_PATH, {"-v", "error", "-i", path, "-t", "2", "-vn", "-c:a",
                                          "pcm_s16le", music}) == 0,
          "Audio source");
    auto cue = engine.ingest(project->folder(), music, Origin::Copy);
    check(cue.file.source.audioOnly && cue.preview->pcm.size() == 96000 * 4, "Import a standalone WAV");
    auto sound = cue.file.source;
    timeline.files.emplace(sound.id, cue.file);
    previews.emplace(sound.id, cue.preview);
    const auto overlay = clipFrom("layer", source, {96, 144}, 36, 1, -1);
    timeline.sequence = applyEdits(seq, Edits{Place{overlay}, SoundRange{"b", Part{{36, 180}, 36, 1}},
                                              Place{clipFrom("music", sound, {0, 48}, 12, -1, 2)},
                                              AdjustSound{"music", Mix{.5, -1, 0, 6}},
                                              TrackMix{2, Track{false, false, true, 1, 0}}});
    auto& fx = timeline.sequence.clips.back().mix;
    fx.eq = {1.5, -2, 1};
    fx.volume = {{0, 1}, {6, 1}, {12, .25}, {30, 1}};
    fx.reduceNoise = true;
    timeline.sequence.limiter = true;
    auto mix = compose(timeline, previews);
    check(marker(mix->frame(35)) == 35 && marker(mix->frame(36)) == 96 && marker(mix->frame(84)) == 84,
          "Upper picture layer");
    check(sample(mix->pcm, 0) == 0 && sample(mix->pcm, 24000) > 8000 && sample(mix->pcm, 24000, 1) == 0,
          "Independent audio placement, solo, pan and gain");
    check(sample(mix->pcm, 120000) == 0, "Cue kept inside end boundary");
    auto nice = engine.renderCut(timeline, temp.path() + "/layered.mov");
    auto reopened = engine.ingest(project->folder(), nice.destination, Origin::Link);
    check(marker(reopened.preview->frame(36)) == 96 && reopened.preview->pcm == mix->pcm,
          "Multitrack export matches preview audio exactly");
    auto expanded = timeline;
    expanded.sequence =
        applyEdits(timeline.sequence,
                   Edits{Move{"layer", 36, videoTracks - 1, 0}, Move{"music", 12, 0, audioTracks - 1},
                         TrackMix{2, Track{}}, TrackMix{audioTracks - 1, timeline.sequence.audio[2]}});
    auto high = compose(expanded, previews);
    check(high->pcm == mix->pcm && high->frame(36) == mix->frame(36),
          "V16 and A32 retain the composited picture and mix");
    auto highMovie = engine.renderCut(expanded, temp.path() + "/expanded.mov");
    auto highRead = engine.ingest(project->folder(), highMovie.destination, Origin::Link);
    check(marker(highRead.preview->frame(36)) == 96 && highRead.preview->pcm == mix->pcm,
          "Highest video and audio tracks reach the final movie");
    Look grade;
    grade.exposure = -1;
    grade.motion = {{0, .5, .5, 1, 1}, {47, .5, .5, 1, 0}};
    timeline.sequence =
        applyEdits(timeline.sequence,
                   Edits{AdjustLook{"layer", grade}, TrackMix{2, Track{false, true, true, 1, 0}}});
    auto modified = compose(timeline, previews);
    auto reference = mix->frame(36).pixelColor(600, 300).red();
    auto actual = modified->frame(36).pixelColor(600, 300).red();
    check(qAbs(actual * 2 - reference) < 4, "Exposure changes image");
    check(marker(modified->frame(83)) == 83, "Zero opacity shows lower layer");
    check(modified->pcm == QByteArray(384000 * 4, 0), "Mute silences soloed audio");
    grade.tones.tint = .75;
    grade.tones.shadows = .6;
    const auto beforeAudioSig = audioSignature(timeline.sequence);
    timeline.sequence = applyEdits(timeline.sequence, Edits{AdjustLook{"layer", grade}});
    check(audioSignature(timeline.sequence) == beforeAudioSig,
          "Picture-only grade edit preserves the audio signature");
    auto graded = compose(timeline, previews, {}, &modified->pcm);
    check(graded->pcm == modified->pcm, "Reused audio mix matches fresh mix");
    auto expected = graded->frame(36).pixelColor(600, 300);
    check(expected.red() > actual + 10, "Advanced grade reaches the preview");
    auto complete = engine.renderCut(timeline, temp.path() + "/look.mp4");
    auto final = engine.ingest(project->folder(), complete.destination, Origin::Link);
    check(qAbs(final.preview->frame(36).pixelColor(600, 300).red() - expected.red()) < 14,
          "Color in export and preview");
    const auto missing = engine.sourcePath(project->folder(), cue.file);
    check(QFile::remove(missing), "Simulate lost cue");
    rejects([&] { engine.renderCut(timeline, temp.path() + "/bad.mov"); }, "missing");
    check(!QFileInfo::exists(temp.path() + "/bad.mov"), "Missing file never produces a partial movie");
    const auto logoPath = temp.filePath("brand.png");
    QImage mark(64, 32, QImage::Format_ARGB32);
    mark.fill(Qt::magenta);
    check(mark.save(logoPath), "Logo fixture");
    Look branded;
    branded.graphic = {"Golden Hour", readLogo(QUrl::fromLocalFile(logoPath)), true};
    Look longTitle;
    longTitle.graphic = {std::string(72, 'M'), {}, true};
    auto longSequence = applyEdits(seq, Edits{AdjustLook{"a", longTitle}});
    auto wrapped = Compositor(longSequence, {1280, 720}).frame(0, [](const Clip&, int) {
        QImage black(1280, 720, QImage::Format_RGB32);
        black.fill(Qt::black);
        return black;
    });
    int top = 720, bottom = 0;
    for (int y = 0; y < 720; ++y)
        for (int x = 0; x < 1280; ++x)
            if (wrapped.pixelColor(x, y).lightness() > 230) {
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
    check(bottom - top > 65 && top > 80 && bottom < 640, "Long titles wrap within the frame");
    branded.fadeIn = branded.fadeOut = 6;
    check(QFile::remove(logoPath), "Original logo removed");
    timeline.sequence =
        applyEdits(seq, Edits{AdjustLook{"a", branded}, AdjustSound{"a", Mix{.5, 0, 6, 6}}});
    auto graphics = compose(timeline, previews);
    const auto rendered = engine.renderCut(timeline, temp.path() + "/graphic.mov");
    auto brandedMovie = engine.ingest(project->folder(), rendered.destination, Origin::Link);
    for (auto video : {graphics, brandedMovie.preview}) {
        const auto img = video->frame(12);
        auto pixel = img.pixelColor(img.width() * 88 / 100, img.height() / 10);
        check(pixel.red() > 210 && pixel.blue() > 210 && pixel.green() < 40,
              "Embedded logo in preview and export");
        check(video->frame(0).pixelColor(100, 100).value() < 10 &&
                  video->frame(47).pixelColor(100, 100).value() < 10,
              "Picture fades at both ends");
        int white = 0;
        for (int y = img.height() * 46 / 100; y < img.height() * 54 / 100; ++y)
            for (int x = img.width() / 3; x < img.width() * 2 / 3; ++x)
                white += img.pixelColor(x, y).lightness() > 230;
        check(white > 80, "Title text is rendered");
        check(sample(video->pcm, 0) == 0 && sample(video->pcm, 95999) == 0 &&
                  std::abs(2 * sample(video->pcm, 24000) - sample(composed->pcm, 24000)) <= 2,
              "Fades and half gain in preview and export");
    }
}
// Tone sources make pitch, level and timing easy to measure without a real recording.
QByteArray tone(double hz, double seconds, int amplitude) {
    QByteArray pcm(int(seconds * sampleRate) * 4, 0);
    for (int i = 0; i < pcm.size() / 4; ++i) {
        const auto v = qint16(amplitude * std::sin(2 * M_PI * hz * i / sampleRate));
        qToLittleEndian(v, pcm.data() + i * 4);
        qToLittleEndian(v, pcm.data() + i * 4 + 2);
    }
    return pcm;
}
int crossings(const QByteArray& pcm, int from, int to) {
    int count = 0;
    for (int i = from + 1; i < to; ++i)
        count += sample(pcm, i - 1) < 0 && sample(pcm, i) >= 0;
    return count;
}
double loudness(const QByteArray& pcm, double from, double to) {
    double sum = 0;
    const int a = int(from * sampleRate), b = int(to * sampleRate);
    for (int i = a; i < b; ++i)
        sum += double(sample(pcm, i)) * sample(pcm, i);
    return std::sqrt(sum / (b - a));
}
void soundShaping() {
    const Source voice{"voice", Rate(), 96, true, true}, music{"music", Rate(), 240, true, true};
    const std::map<Id, QByteArray> pcm{{"voice", tone(440, 4, 9000)}, {"music", tone(220, 10, 6000)}};
    const auto read = [&](const Id& id) { return pcm.at(id); };
    auto seq = applyEdits(Sequence("s"), Edits{Place{clipFrom("a", voice, {0, 96}, 0, -1, 0)}});
    for (int speed : {50, 80, 150, 300}) {
        const auto changed = applyEdits(seq, Edits{Retime{"a", speed}});
        const auto mix = mixSamples(changed, read);
        check(mix.size() / 4 == changed.rate.sampleAt(changed.length()), "Length follows the speed");
        const int from = 12000, to = int(mix.size() / 4) - 12000;
        const double hz = double(crossings(mix, from, to)) * sampleRate / (to - from);
        check(std::abs(hz - 440) < 9, "Voices keep their pitch at another speed");
        check(loudness(mix, .25, .6) > 5400 && loudness(mix, .25, .6) < 7000, "Level is unchanged");
    }
    // Speech from 3 to 5 seconds over ten seconds of music.
    auto scored = applyEdits(Sequence("d"), Edits{Place{clipFrom("m", music, {0, 240}, 0, -1, 1)},
                                                  Place{clipFrom("a", voice, {0, 48}, 72, -1, 0)}});
    scored = applyEdits(scored, Edits{TrackMix{0, Track{false, false, false, .05, 0}}});
    const auto plain = mixSamples(scored, read);
    auto ducked = applyEdits(scored, Edits{TrackMix{1, Track{false, false, false, 1, 0, .75}}});
    const auto dipped = mixSamples(ducked, read);
    check(std::abs(loudness(plain, .5, 1.5) - loudness(dipped, .5, 1.5)) < 2 &&
              std::abs(loudness(plain, 8, 9) - loudness(dipped, 8, 9)) < 2,
          "Music plays at full level away from speech");
    check(loudness(dipped, 3.5, 4.5) < loudness(plain, 3.5, 4.5) * .35, "Music dips under speech");
    check(audioSignature(scored) != audioSignature(ducked), "Ducking rebuilds the mix");
    const auto levels = soundLevels(dipped);
    check(levels.size() == 1000 && std::abs(levels[50] - 6000 / 32768. / std::sqrt(2)) < .01,
          "A hundred level readings a second");

    // Independent audio crossfade with spare handles (true overlap).
    const Source sfxA{"sfxA", Rate(), 48, true, true}, sfxB{"sfxB", Rate(), 48, true, true};
    const std::map<Id, QByteArray> sfxPcm{{"sfxA", tone(440, 2, 10000)},
                                          {"sfxB", tone(220, 2, 10000)}};
    const auto readSfx = [&](const Id& id) { return sfxPcm.at(id); };
    auto joinSeq = applyEdits(Sequence("xf"), Edits{Place{clipFrom("a", sfxA, {0, 24}, 0, -1, 0)},
                                                    Place{clipFrom("b", sfxB, {0, 24}, 24, -1, 0)}});
    const auto hardSig = audioSignature(joinSeq);
    Mix xf;
    xf.crossfade = 12;
    auto xfed = applyEdits(joinSeq, Edits{AdjustSound{"b", xf}});
    check(audioSignature(xfed) != hardSig, "Audio crossfade invalidates cached audio signature");
    const auto xfMix = mixSamples(xfed, readSfx);
    check(xfMix.size() / 4 == xfed.rate.sampleAt(48), "Crossfade preserves timeline length");
    // Mid-crossfade (at frame 30, sample ~60000) blends both outgoing tail and incoming head.
    check(loudness(xfMix, 1.0, 1.45) > 5000, "Overlap crossfade stays audible across cut");

    // Independent audio crossfade with NO spare handle falls back to equal-power butt crossfade.
    auto tightSeq = applyEdits(Sequence("xfTight"), Edits{Place{clipFrom("a", sfxA, {24, 48}, 0, -1, 0)},
                                                          Place{clipFrom("b", sfxB, {0, 24}, 24, -1, 0)}});
    auto tightXf = applyEdits(tightSeq, Edits{AdjustSound{"b", xf}});
    const auto tightMix = mixSamples(tightXf, readSfx);
    check(std::abs(sample(tightMix, int(tightXf.rate.sampleAt(24)))) < 100,
          "Butt crossfade dips cleanly to zero at the cut when no spare handle exists");
    check(loudness(tightMix, 0.0, 0.4) > 5000 && loudness(tightMix, 1.6, 2.0) > 5000,
          "Butt crossfade keeps body levels intact");

    // Linked clip whose soundSource differs from its video source renders the linked soundSource.
    const Source vid{"vid", Rate(), 48, false};
    auto linkedSeq = applyEdits(
        Sequence("dual"),
        Edits{Place{clipFrom("v", vid, {0, 24}, 0, 0, -1)},
              Place{clipFrom("m", sfxB, {0, 24}, 0, -1, 0)}, LinkClips{"v", "m"}});
    const auto dualMix = mixSamples(linkedSeq, readSfx);
    check(dualMix.size() / 4 == linkedSeq.rate.sampleAt(24) && loudness(dualMix, 0.1, 0.9) > 5000,
          "Linked clip with separate soundSource mixes its linked audio stream");

    // Centered audio crossfade with handles on both clips stays equal-power across the cut.
    auto cenSeq = applyEdits(Sequence("xfCenter"),
                             Edits{Place{clipFrom("a", sfxA, {0, 36}, 0, -1, 0)},
                                   Place{clipFrom("b", sfxB, {12, 48}, 36, -1, 0)},
                                   AdjustSound{"b", xf}});
    const auto cenSig = audioSignature(cenSeq);
    const auto cenMix = mixSamples(cenSeq, readSfx);
    check(cenSig != hardSig && cenMix.size() / 4 == cenSeq.rate.sampleAt(72),
          "Centered audio crossfade preserves timeline length and updates audio signature");
    // Cut is at frame 36 = 1.5s; centered crossfade spans [30, 42) = [1.25s, 1.75s).
    check(loudness(cenMix, 1.25, 1.5) > 5000 && loudness(cenMix, 1.5, 1.75) > 5000 &&
              loudness(cenMix, 1.45, 1.55) > 5000,
          "Centered audio crossfade maintains equal-power loudness across both sides of cut");
}
void pictureShaping() {
    const Source red{"red", Rate(), 48, false}, blue{"blue", Rate(), 48, false};
    const auto read = [](const Clip& clip, int frame) {
        QImage image(160, 90, QImage::Format_RGB32);
        image.fill(clip.source.id == "red" ? qRgb(200, frame, 0) : qRgb(0, frame, 200));
        for (int y = 0; y < 90; ++y)
            image.setPixel(0, y, qRgb(255, 255, 255)); // Marks the left edge of the source.
        return image;
    };
    auto seq =
        applyEdits(Sequence("p"), Edits{Place{clipFrom("a", red, {0, 24}, 0)},
                                        Place{clipFrom("b", blue, {0, 24}, 24)}, Dissolve{"b", 9}});
    Compositor graph(seq, {160, 90});
    check(graph.frame(23, read).pixelColor(80, 45) == QColor(200, 23, 0), "Before the dissolve");
    const auto middle = graph.frame(28, read).pixelColor(80, 45);
    check(std::abs(middle.red() - 100) < 4 && std::abs(middle.blue() - 100) < 4 &&
              std::abs(middle.green() - 16) < 3,
          "Both pictures move through the middle of a dissolve");
    check(graph.frame(33, read).pixelColor(80, 45) == QColor(0, 9, 200), "After the dissolve");
    auto late =
        applyEdits(Sequence("l"), Edits{Place{clipFrom("a", red, {24, 48}, 0)},
                                        Place{clipFrom("b", blue, {0, 24}, 24)}, Dissolve{"b", 9}});
    check(late.get("a").lead().end() == 24 &&
              Compositor(late, {160, 90}).frame(28, read).pixelColor(80, 45).green() > 20,
          "The outgoing shot holds its last frame when no footage is left");
    // Centered picture dissolve using handles on both clips: frames 30..41 blend smoothly,
    // frame 29 is pure outgoing 'a', frame 42 is pure incoming 'b', and no outgoing frame freezes.
    auto cenPic =
        applyEdits(Sequence("cp"), Edits{Place{clipFrom("a", red, {0, 36}, 0)},
                                         Place{clipFrom("b", blue, {12, 48}, 36)}, Dissolve{"b", 12}});
    Compositor cenGraph(cenPic, {160, 90});
    check(cenGraph.frame(29, read).pixelColor(80, 45) == QColor(200, 29, 0),
          "Frame before centered dissolve is pure outgoing");
    const auto preCut = cenGraph.frame(32, read).pixelColor(80, 45);
    const auto atCut = cenGraph.frame(36, read).pixelColor(80, 45);
    const auto postCut = cenGraph.frame(39, read).pixelColor(80, 45);
    check(preCut.red() > 120 && preCut.blue() > 20 && preCut.blue() < 90,
          "Pre-cut dissolve blends incoming head handle over outgoing");
    check(std::abs(atCut.red() - atCut.blue()) < 30 && atCut.red() > 70 && atCut.blue() > 70,
          "At-cut frame is near midpoint of centered dissolve");
    check(postCut.blue() > 120 && postCut.red() > 20 && postCut.red() < 90 && postCut.green() > 12,
          "Post-cut dissolve advances outgoing tail handle without freezing");
    check(cenGraph.frame(42, read).pixelColor(80, 45) == QColor(0, 18, 200),
          "Frame after centered dissolve is pure incoming");
    auto tall = applyEdits(seq, Edits{SetFrame{{9, 16, true}}});
    const auto cropped = Compositor(tall, {90, 160}).frame(0, read);
    check(cropped.size() == QSize(90, 160) && cropped.pixelColor(45, 2).red() > 190 &&
              cropped.pixelColor(0, 80).green() < 20,
          "Fill crops the sides");
    tall = applyEdits(tall, Edits{SetFrame{{9, 16, false}}});
    const auto fitted = Compositor(tall, {90, 160}).frame(0, read);
    check(fitted.pixelColor(45, 2) == QColor(0, 0, 0) && fitted.pixelColor(45, 80).red() > 190,
          "Fit keeps the whole picture");
    const Source talk{"red", Rate(), 48, true};
    auto spoken =
        applyEdits(Sequence("c"), Edits{Place{clipFrom("a", talk, {0, 48})},
                                        SetCaptions{{true, CaptionPlace::Bottom, 100, true, true}}});
    const Speech speech{{"red", {{0, 24000, "Look"}, {24000, 36000, "up."}}}};
    Compositor captioned(spoken, {640, 360}, speech);
    const auto wide = [&](int frame) {
        return captioned.frame(frame, [&](const Clip&, int) {
            QImage image(640, 360, QImage::Format_RGB32);
            image.fill(qRgb(90, 90, 90));
            return image;
        });
    };
    const auto count = [](const QImage& image, auto match) {
        int found = 0;
        for (int y = image.height() / 2; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                found += match(image.pixelColor(x, y));
        return found;
    };
    const auto white = [](QColor c) { return c.lightness() > 235; };
    const auto gold = [](QColor c) { return c.red() > 210 && c.blue() < 150 && c.green() > 150; };
    check(count(wide(2), white) > 20 && count(wide(2), gold) > 20, "Captions mark the spoken word");
    check(count(wide(46), white) == 0, "Captions clear after speech");
    check(!graph.frame(0, read).isNull() &&
              Timeline{{}, seq, {{"red", {red, {}, {}, {}, {}, 160, 90, {}}}}}.canvas() ==
                  QSize(160, 90),
          "Default canvas follows the source");
    const Source portrait{"tall", Rate(), 100, false};
    auto mixedFrames =
        applyEdits(Sequence("wide"), Edits{Place{clipFrom("one", red, {0, 24})},
                                           Place{clipFrom("two", portrait, {0, 24}, 0, 1, -1)}});
    Timeline mixed{{},
                   mixedFrames,
                   {{"red", {red, {}, {}, {}, {}, 1920, 1080, {}}},
                    {"tall", {portrait, {}, {}, {}, {}, 720, 1280, {}}}}};
    mixed.sequence = applyEdits(mixed.sequence, Edits{ShiftTrack{Lane::Video, 1, 0}});
    check(mixed.canvas() == QSize(1920, 1080), "Layer order cannot change the output dimensions");
    Timeline shaped{{}, tall, {{"red", {red, {}, {}, {}, {}, 1920, 1080, {}}}}};
    check(shaped.canvas() == QSize(1080, 1920), "A vertical film keeps the short side");
    shaped.shortSide = 720;
    check(shaped.canvas() == QSize(720, 1280), "Export at a smaller size");
}
void newSettingsExport(const QString& path) {
    QTemporaryDir temp;
    auto project = Project::create(temp.path() + "/shape.aureon", "Shape");
    Engine engine(temp.path() + "/cache");
    const auto video = engine.ingest(project->folder(), path, Origin::Copy);
    const auto source = video.file.source;
    Timeline timeline{
        project->folder(),
        applyEdits(Sequence("x"), Edits{Place{clipFrom("a", source, {0, 48})},
                                        Place{clipFrom("b", source, {120, 168}, 48)}, Dissolve{"b", 12},
                                        Retime{"a", 200}, SetFrame{{1, 1, true}},
                                        SetCaptions{{true, CaptionPlace::Bottom, 100, true, false}}}),
        {{source.id, video.file}},
        {{source.id, {{0, 48000, "Up"}, {48000, 90000, "we"}, {90000, 95000, "go."}}}}};
    timeline.shortSide = 360;
    const auto preview = compose(timeline, {{source.id, video.preview}});
    const auto receipt = engine.renderCut(timeline, temp.path() + "/square.mp4");
    const auto movie = engine.ingest(project->folder(), receipt.destination, Origin::Link);
    check(movie.file.width == 360 && movie.file.height == 360 && receipt.frames == 72,
          "Export uses the new shape, speed and size");
    for (int frame : {2, 20, 29, 34, 60}) {
        const auto a =
            preview->frame(frame).scaled(36, 36, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const auto b =
            movie.preview->frame(frame).scaled(36, 36, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        int difference = 0;
        for (int y = 0; y < 36; ++y)
            for (int x = 0; x < 36; ++x)
                difference += std::abs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y)));
        check(difference / (36 * 36) < 5, "Export matches the preview");
    }
    // A plain single clip normally copies the source path. A smaller size must still be honored.
    timeline = {project->folder(),
                applyEdits(Sequence("y"), Edits{Insert{"a", source}}),
                {{source.id, video.file}}};
    timeline.shortSide = 360;
    const auto small = engine.renderCut(timeline, temp.path() + "/small.mov");
    const auto resized = engine.ingest(project->folder(), small.destination, Origin::Link);
    check(resized.file.width == 640 && resized.file.height == 360 && small.frames == 240,
          "Resize an untouched clip");
}
// Stopping an export leaves part of a frame on its way to the encoder. The sanitizer build
// reports any read of that picture after it is gone.
void stopExport(const QString& path) {
    QTemporaryDir temp;
    auto project = Project::create(temp.path() + "/stop.aureon", "Stop");
    Engine engine(temp.path() + "/cache");
    const auto video = engine.ingest(project->folder(), path, Origin::Copy);
    const auto source = video.file.source;
    const Timeline timeline{project->folder(),
                            applyEdits(Sequence("x"), Edits{Place{clipFrom("a", source, {0, 96})},
                                                            AdjustLook{"a", {.exposure = 0.2}}}),
                            {{source.id, video.file}}};
    for (int delay = 0; delay < 24; delay += 2) {
        Work stop;
        std::thread cancel;
        stop.progress = [&](int) {
            if (!cancel.joinable())
                cancel = std::thread([flag = stop.cancelled, delay] {
                    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
                    flag->store(true);
                });
        };
        const auto movie = temp.path() + QString("/stopped%1.mp4").arg(delay);
        rejects([&] { engine.renderCut(timeline, movie, stop); }, "cancel");
        cancel.join();
        check(!QFile::exists(movie), "A stopped export leaves no movie");
    }
}
void extensionMedia(const QString& path) {
    // Audio WSOLA extension: tail and head.
    const auto orig = tone(440, 2.0, 8000);
    const Sample extra = sampleRate; // +1 s
    const auto tailExt = extendAudio(orig, extra, false, {});
    check(tailExt.size() == orig.size() + extra * 4, "Tail audio extend adds exact sample count");
    check(tailExt.left(sampleRate * 4) == orig.left(sampleRate * 4),
          "Tail audio extend preserves original head identically");
    // Boundary should not have a huge discontinuity jump.
    const int seam = int(orig.size() / 4);
    check(std::abs(sample(tailExt, seam) - sample(tailExt, seam - 1)) < 4000,
          "Tail audio extend has smooth splice");
    check(loudness(tailExt, 2.1, 2.9) > 3500, "Tail audio extend stays audible");

    const auto headExt = extendAudio(orig, extra, true, {});
    check(headExt.size() == orig.size() + extra * 4, "Head audio extend adds exact sample count");
    check(headExt.right(sampleRate * 4) == orig.right(sampleRate * 4),
          "Head audio extend preserves original tail identically");
    check(loudness(headExt, 0.1, 0.9) > 3500, "Head audio extend stays audible");

    Work cancelled;
    cancelled.cancel();
    rejects([&] { extendAudio(orig, extra, false, cancelled); }, "cancel");

    // Stitch audio extension.
    const auto extClip = tone(330, 1.0, 7000);
    const auto stitchedTail = stitchAudioExtension(orig, extClip, extra, false);
    check(stitchedTail.size() == orig.size() + extra * 4 &&
              loudness(stitchedTail, 2.2, 2.8) > 3500,
          "Stitch audio extension appends with crossfade");
    const auto stitchedHead = stitchAudioExtension(orig, extClip, extra, true);
    check(stitchedHead.size() == orig.size() + extra * 4 &&
              loudness(stitchedHead, 0.2, 0.8) > 3500,
          "Stitch audio extension prepends with crossfade");

    // Local video extension (Hold & Flow) and AI video stitch.
    QTemporaryDir temp;
    check(temp.isValid(), "Extension scratch dir");
    Engine engine(temp.path() + "/cache");
    const auto info = engine.inspect(path);
    const MediaFile srcFile{Source{"src", info.rate, info.frames, info.hasAudio},
                            {},
                            "sample.mov",
                            path.toStdString(),
                            Origin::Link,
                            info.width,
                            info.height,
                            info.streams};

    const auto holdOut = temp.filePath("hold_tail.mov");
    extendVideoLocally(path, srcFile, 0, 24, 12, false, LocalVideoExtend::Hold, true, holdOut, {});
    const auto holdInfo = engine.inspect(holdOut);
    check(holdInfo.frames == 36 && holdInfo.width == info.width && holdInfo.height == info.height &&
              holdInfo.rate == info.rate && holdInfo.hasAudio,
          "Local Hold tail extend produces exact frame count, geometry, rate, and audio");

    const auto flowOut = temp.filePath("flow_head.mov");
    extendVideoLocally(path, srcFile, 12, 36, 12, true, LocalVideoExtend::Flow, true, flowOut, {});
    const auto flowInfo = engine.inspect(flowOut);
    check(flowInfo.frames == (info.frames - 12) + 12 && flowInfo.width == info.width &&
              flowInfo.height == info.height && flowInfo.hasAudio,
          "Local Flow head extend produces exact frame count and preserves trailing frames");

    const auto stitchTailOut = temp.filePath("stitch_tail.mov");
    stitchVideoExtension(path, srcFile, 0, 24, path, 12, false, true, stitchTailOut, {});
    const auto stitchTailInfo = engine.inspect(stitchTailOut);
    check(stitchTailInfo.frames == 36 && stitchTailInfo.width == info.width &&
              stitchTailInfo.height == info.height && stitchTailInfo.hasAudio,
          "Stitch tail video extension produces exact frame count and audio");

    const auto stitchHeadOut = temp.filePath("stitch_head.mov");
    stitchVideoExtension(path, srcFile, 12, 36, path, 12, true, false, stitchHeadOut, {});
    const auto stitchHeadInfo = engine.inspect(stitchHeadOut);
    check(stitchHeadInfo.frames == (info.frames - 12) + 12 && stitchHeadInfo.width == info.width &&
              stitchHeadInfo.height == info.height,
          "Stitch head video extension reverses continuation and preserves tail");
}
// Cut frames out of the numbered sample to stand in for generated footage.
QString excerptOf(const QString& movie, const QString& destination, int first, int count) {
    QProcess cut;
    cut.start(QStringLiteral(FFMPEG_PATH),
              {"-v", "error", "-y", "-i", movie, "-vf",
               QString("trim=start_frame=%1:end_frame=%2,setpts=PTS-STARTPTS").arg(first).arg(first + count),
               "-an", "-c:v", "libx264", "-crf", "12", destination});
    check(cut.waitForFinished(30000) && cut.exitCode() == 0, "Prepare a continuation");
    return destination;
}
// The sample's sunset barely moves. Send something across it.
QString movingFootage(const QString& sample, const QString& path) {
    check(QProcess::execute(QStringLiteral(FFMPEG_PATH),
                            {"-v", "error", "-i", sample, "-filter_complex",
                             "testsrc=size=360x240:rate=24[box];[0:v][box]overlay=x='60+n*7':y=220:"
                             "shortest=1",
                             "-t", "5", "-c:v", "libx264", "-crf", "12", "-pix_fmt", "yuv420p", "-c:a",
                             "pcm_s16le", path}) == 0,
          "Prepare footage with a moving subject");
    return path;
}
MediaFile linked(const Engine& engine, const QString& path) {
    const auto info = engine.inspect(path);
    return {Source{"src", info.rate, info.frames, info.hasAudio},
            {},
            "moving.mov",
            path.toStdString(),
            Origin::Link,
            info.width,
            info.height,
            info.streams};
}
std::vector<int> frameNumbers(const Preview& preview) {
    std::vector<int> numbers;
    for (int i = 0; i < preview.frameCount(); ++i)
        numbers.push_back(marker(preview.frame(i)));
    return numbers;
}
void continuationSeams(const QString& sample) {
    QTemporaryDir temp;
    const auto path = movingFootage(sample, temp.filePath("moving.mov"));
    Engine engine(temp.path() + "/cache");
    const auto file = linked(engine, path);
    const auto frames = [&](const QString& movie) {
        QDir().mkpath(temp.filePath("project"));
        return frameNumbers(*engine.ingest(temp.filePath("project"), movie, Origin::Link).preview);
    };
    const auto counting = [](const std::vector<int>& numbers, int first) {
        for (int i = 0; i < std::ssize(numbers); ++i)
            if (numbers[size_t(i)] != first + i)
                return false;
        return true;
    };
    // The model went back four frames before carrying on. The joined shot must not.
    check(file.source.frames == 120, "Five seconds of motion");
    const auto replay = excerptOf(path, temp.filePath("replay.mp4"), 44, 36);
    const auto tail = temp.filePath("tail.mov");
    const int added = stitchVideoExtension(path, file, 0, 48, replay, 24, false, true, tail, {});
    const auto shown = frames(tail);
    check(added == 24 && shown.size() == 72 && counting(shown, 0),
          "A continuation that steps back still joins in one motion");
    // A take shorter than the request ends the shot early. It never holds a frozen picture.
    const auto brief = excerptOf(path, temp.filePath("brief.mp4"), 47, 13);
    const auto ending = temp.filePath("ending.mov");
    const int fewer = stitchVideoExtension(path, file, 0, 48, brief, 24, false, true, ending, {});
    const auto last = frames(ending);
    check(fewer == 12 && last.size() == 60 && counting(last, 0),
          "A short continuation ends without frozen frames");
}
void shotRepairs(const QString& sample) {
    QTemporaryDir temp;
    const auto clean = movingFootage(sample, temp.filePath("moving.mov"));
    // Join it the way an uneven extension would: frame 56 to 59 play twice.
    const auto path = temp.filePath("glitch.mov");
    check(QProcess::execute(QStringLiteral(FFMPEG_PATH),
                            {"-v", "error", "-i", clean, "-i", clean, "-filter_complex",
                             "[0:v]trim=end_frame=60,setpts=PTS-STARTPTS[a];[1:v]trim=start_frame=56:"
                             "end_frame=100,setpts=PTS-STARTPTS[b];[a][b]concat=n=2:v=1",
                             "-c:v", "libx264", "-crf", "10", "-pix_fmt", "yuv420p", path}) == 0,
          "Prepare a shot that steps back");
    Engine engine(temp.filePath("cache"));
    QDir().mkpath(temp.filePath("project"));
    const auto open = [&](const QString& movie) {
        return engine.ingest(temp.filePath("project"), movie, Origin::Link);
    };
    const auto before = open(path);
    const auto found = findGlitches(previewStrip(*before.preview, {0, 104}));
    check(found.size() == 1 && found[0].kind == GlitchKind::StepBack && found[0].first == 60 &&
              found[0].count == 4,
          "Find the step back in real footage");
    const auto fixed = temp.filePath("fixed.mov");
    repairMotion(path, before.file, {12, 100}, {8, 104}, found, fixed, {});
    const auto after = open(fixed);
    check(after.file.source.frames == 96 && after.file.width == 1280 && !after.file.source.hasAudio &&
              findGlitches(previewStrip(*after.preview, {0, 96})).isEmpty(),
          "The repaired shot keeps its length and never steps back");
    const auto was = frameNumbers(*before.preview), now = frameNumbers(*after.preview);
    check(std::equal(now.begin(), now.begin() + 60 - 12 - 8, was.begin() + 8) &&
              std::equal(now.end() - 28, now.end(), was.end() - 28),
          "Frames away from the glitch stay as they were");
    rejects([&] { repairMotion(path, before.file, {12, 100}, {8, 104}, {}, fixed + ".mov", {}); },
            "nothing to repair");
    rejects(
        [&] {
            repairMotion(path, before.file, {61, 100}, {8, 104}, found, fixed + ".mov", {});
        },
        "outside this shot");

    // An edited stretch comes back at another size, rate and length. Only that stretch changes.
    const auto take = temp.filePath("take.mp4");
    check(QProcess::execute(QStringLiteral(FFMPEG_PATH),
                            {"-v", "error", "-f", "lavfi", "-i", "color=red:size=640x360:rate=30:d=2.0",
                             "-c:v", "libx264", "-pix_fmt", "yuv420p", take}) == 0,
          "Prepare an edited take");
    const auto merged = temp.filePath("merged.mov");
    applyEditedFootage(path, before.file, {0, 104}, {0, 104}, {24, 73}, take, merged, {});
    const auto edited = open(merged);
    const auto red = [&](int frame) {
        const auto color = edited.preview->frame(frame).pixelColor(640, 100);
        return color.red() > 200 && color.green() < 60;
    };
    check(edited.file.source.frames == 104 && !red(23) && red(30) && red(66) && !red(73) && !red(74),
          "The edit covers its range and blends at both ends");
    const auto kept = frameNumbers(*edited.preview);
    check(std::equal(kept.begin(), kept.begin() + 24, was.begin()) &&
              std::equal(kept.begin() + 73, kept.end(), was.begin() + 73),
          "Footage around the edit is untouched");

    const auto excerpt = temp.filePath("excerpt.mp4");
    writeExcerpt(path, before.file, {20, 92}, 1080, excerpt, {});
    const auto sent = engine.inspect(excerpt);
    check(sent.frames == 72 && sent.width == 1920 && sent.height == 1080 && !sent.hasAudio,
          "Send only the chosen moment, without its sound");
}
void audioConsistencyMedia(const QString& path) {
    // 1. integratedLoudness distinguishes quiet, loud, and silent signals.
    const auto quiet = tone(1000, 2.0, 1300);   // ~ -28 dBFS peak (~ -31 RMS)
    const auto loud = tone(1000, 2.0, 10362);   // ~ -10 dBFS peak (~ -13 RMS)
    const QByteArray silence(sampleRate * 2 * 4, 0);
    const double qLufs = integratedLoudness(quiet, 0, quiet.size() / 4);
    const double lLufs = integratedLoudness(loud, 0, loud.size() / 4);
    const double sLufs = integratedLoudness(silence, 0, silence.size() / 4);
    check(qLufs < -24.0 && qLufs > -36.0 && lLufs > -16.0 && lLufs < -6.0 && lLufs > qLufs + 14.0 &&
              sLufs <= -70.0,
          "integratedLoudness measures quiet, loud, and silent stereo PCM accurately");

    // 2. levelAudioPcm lifts a quiet clip toward -16 LUFS without clipping.
    const auto leveledQuiet = levelAudioPcm(quiet, -16.0);
    const double leveledQLufs = integratedLoudness(leveledQuiet, 0, leveledQuiet.size() / 4);
    int maxAbs = 0;
    for (Sample i = 0; i < leveledQuiet.size() / 4; ++i)
        for (int c = 0; c < 2; ++c)
            maxAbs = std::max(maxAbs, std::abs(int(sample(leveledQuiet, int(i), c))));
    check(std::abs(leveledQLufs - (-16.0)) <= 2.5 && maxAbs <= 29200,
          "levelAudioPcm normalizes quiet audio to -16 LUFS within headroom limit");

    // 3. levelAudioPcm rides an intra-clip 12 dB drop-off smoothly without pumping silence.
    const auto firstHalf = tone(440, 2.0, 5200);
    const auto secondHalf = tone(440, 2.0, 1300);
    QByteArray dropClip = firstHalf + secondHalf;
    const auto ridden = levelAudioPcm(dropClip, -16.0);
    const Sample half = ridden.size() / 8;
    const double part1 = integratedLoudness(ridden, 0, half);
    const double part2 = integratedLoudness(ridden, half, ridden.size() / 4);
    check(std::abs(part1 - part2) <= 3.5,
          "levelAudioPcm reduces intra-clip 12 dB drop-off to within 3.5 LU");
    check(levelAudioPcm(silence, -16.0) == silence,
          "levelAudioPcm leaves near-silent clips completely untouched");

    // 4. planClipLeveling emits sparse editable volume keyframes for a drop-off clip.
    double clipGain = 1.0;
    const auto keys = planClipLeveling(dropClip, 0, dropClip.size() / 4, Rate(), 100, clipGain, -16.0);
    double earlyGain = 0, lateGain = 0;
    int earlyN = 0, lateN = 0;
    for (const auto& k : keys) {
        if (k.frame < 40) {
            earlyGain += k.gain;
            ++earlyN;
        } else if (k.frame >= 56) {
            lateGain += k.gain;
            ++lateN;
        }
        check(k.gain >= 0.25 && k.gain <= 3.5, "planClipLeveling keyframe gain stays in safe bounds");
    }
    check(keys.size() >= 2 && earlyN > 0 && lateN > 0 && (lateGain / lateN) >= (earlyGain / earlyN) * 1.4,
          "planClipLeveling boosts soft trailing half with sparse editable keyframes");
    double silentGain = 0.0;
    const auto silentKeys = planClipLeveling(silence, 0, silence.size() / 4, Rate(), 100, silentGain);
    check(silentGain == 1.0 && silentKeys.empty(),
          "planClipLeveling leaves silent clip at unity with no keyframes");

    // 5. normalizeAudioFile copies video stream bit-exact and levels quiet audio in an MP4.
    QTemporaryDir temp;
    check(temp.isValid(), "Audio normalize scratch dir");
    const QString quietMp4 = temp.filePath("quiet.mp4");
    const QString leveledMp4 = temp.filePath("leveled.mp4");
    check(QProcess::execute(encoder(),
                            {"-nostdin", "-hide_banner", "-v", "error", "-y", "-i", path, "-t", "2",
                             "-af", "volume=-2dB", "-c:v", "libx264", "-preset", "ultrafast",
                             "-pix_fmt", "yuv420p", "-c:a", "aac", "-ar", "48000", "-ac", "2",
                             quietMp4}) == 0,
          "Create quiet MP4 fixture");
    Engine engine(temp.path() + "/cache");
    const auto beforeInfo = engine.inspect(quietMp4);
    check(normalizeAudioFile(quietMp4, leveledMp4, false, {}, -16.0),
          "normalizeAudioFile processes quiet MP4 audio");
    const auto afterInfo = engine.inspect(leveledMp4);
    check(afterInfo.frames == beforeInfo.frames && afterInfo.width == beforeInfo.width &&
              afterInfo.height == beforeInfo.height && afterInfo.hasAudio,
          "normalizeAudioFile preserves exact video frame count and geometry");
    const auto beforeAsset = engine.ingest(temp.path(), quietMp4, Origin::Link, {}, {});
    const auto afterAsset = engine.ingest(temp.path(), leveledMp4, Origin::Link, {}, {});
    const double beforeLufs =
        integratedLoudness(beforeAsset.preview->pcm, 0, beforeAsset.preview->pcm.size() / 4);
    const double afterLufs =
        integratedLoudness(afterAsset.preview->pcm, 0, afterAsset.preview->pcm.size() / 4);
    check(afterLufs > beforeLufs + 4.0 && std::abs(afterLufs - (-16.0)) <= 4.0,
          "normalizeAudioFile meaningfully lifts quiet MP4 audio toward -16 LUFS (before=" +
              std::to_string(beforeLufs) + " after=" + std::to_string(afterLufs) + ")");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const auto sample = app.arguments().at(1), part = app.arguments().value(2);
    return runTests([&] {
        if (part == "repair")
            return shotRepairs(sample);
        if (part == "stop")
            return stopExport(sample);
        if (part == "extend") {
            continuationSeams(sample);
            return extensionMedia(sample);
        }
        separateMusic();
        soundShaping();
        pictureShaping();
        newSettingsExport(sample);
        testMedia(sample);
        audioConsistencyMedia(sample);
    });
}

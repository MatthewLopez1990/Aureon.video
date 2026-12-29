#include "Checks.hpp"
#include "creative/ClipReports.hpp"
#include <QGuiApplication>
#include <QtEndian>
#include <cmath>

using namespace aureon;
using namespace aureon::creative;
namespace {
media::PreviewPtr fixture(int frames, const std::function<QImage(int)>& image) {
    auto preview = std::make_shared<media::Preview>();
    preview->virtualFrames = frames;
    preview->renderFrame = image;
    return preview;
}
QImage steady(int f) {
    QImage image(100, 60, QImage::Format_RGB32);
    image.fill(QColor(95 + f % 32, 130, 160));
    return image;
}
void blankEdges() {
    const auto clip = clipFrom("first", Source{"move", Rate(), 240, false}, {10, 240});
    const auto preview = fixture(240, [](int f) {
        auto image = steady(f);
        if (f < 32 || f >= 214)
            image.fill(Qt::black);
        return image;
    });
    check(usableIn(clip, preview, Rate(), {}) == Span{32, 214}, "Trim dark leaders and tails at real frame boundaries");
    check(usableIn(clip, fixture(240, steady), Rate(), {}) == Span{10, 240}, "Footage that is visible throughout stays whole");
    const auto night = fixture(240, [](int f) {
        QImage image(100, 60, QImage::Format_RGB32);
        image.fill(QColor(9 + f % 2, 9, 12));
        return image;
    });
    check(usableIn(clip, night, Rate(), {}) == Span{10, 240}, "A dark scene is still a scene");
    const auto black = fixture(240, [](int) {
        QImage image(100, 60, QImage::Format_RGB32);
        image.fill(Qt::black);
        return image;
    });
    check(!usableIn(clip, black, Rate(), {}).size(), "Nothing can be used of a black clip");
    media::Work cancelled;
    cancelled.cancel();
    rejects([&] { usableIn(clip, preview, Rate(), cancelled); }, "ancel");
}
void soundAndLook() {
    Sequence seq("sweet");
    const Source s1{"s1", Rate(), 96, true}, s2{"s2", Rate(), 96, true};
    seq.clips.push_back(clipFrom("c1", s1, {0, 96}, 0));
    seq.clips.push_back(clipFrom("c2", s2, {0, 96}, 96));

    // Steady sine wave in s1; loud first half + soft tail drop-off in s2.
    auto makeTone = [](int frames, auto ampAt) {
        auto p = std::make_shared<media::Preview>();
        p->virtualFrames = frames;
        p->renderFrame = steady;
        const int total = frames * 2000;
        p->pcm.resize(total * 4);
        for (int i = 0; i < total; ++i) {
            const double a = ampAt(double(i) / 48000.0);
            const auto v = qint16(std::lround(a * 32767.0 * std::sin(2.0 * 3.1415926535 * 440.0 * i / 48000.0)));
            qToLittleEndian(v, p->pcm.data() + i * 4);
            qToLittleEndian(v, p->pcm.data() + i * 4 + 2);
        }
        return p;
    };
    auto p1 = makeTone(96, [](double) { return 0.25; });
    auto p2 = makeTone(96, [](double t) { return t < 2.0 ? 0.35 : 0.08; });
    p1->renderFrame = [](int) {
        QImage img(48, 32, QImage::Format_RGB32);
        img.fill(QColor(80, 90, 120));
        return img;
    };
    p2->renderFrame = [](int) {
        QImage img(48, 32, QImage::Format_RGB32);
        img.fill(QColor(190, 165, 130));
        return img;
    };
    media::PreviewMap sources{{"s1", p1}, {"s2", p2}};

    const auto audio = analyzeAudio(seq, sources, {});
    check(audio.size() == 2 && !audio[0].hasDropOff && audio[1].hasDropOff && audio[1].dropOffDb > 4.5,
          "analyzeAudio detects intra-clip soft tail drop-off");
    check(audio[0].harshEnd && audio[1].harshStart, "analyzeAudio detects abrupt unfaded cut edges");

    const auto visuals = analyzeVisuals(seq, sources, {});
    check(visuals.size() == 2 && visuals[1].luma > visuals[0].luma + 40.0,
          "analyzeVisuals measures clip brightness and warmth");
    const auto colorEdits = matchSequenceColor(seq, sources, {});
    check(colorEdits.size() == 2, "matchSequenceColor adjusts both V1 clips toward median");
    const auto matched = applyEdits(seq, colorEdits);
    check(matched.get("c1").look.exposure > 0 && matched.get("c2").look.exposure < 0 &&
              matched.get("c1").look.warmth > 0 && matched.get("c2").look.warmth < 0,
          "matchSequenceColor brings dark/cool and bright/warm clips closer");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        blankEdges();
        soundAndLook();
    });
}

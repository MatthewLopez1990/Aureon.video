#include "Checks.hpp"
#include "media/Seam.hpp"
#include <QCoreApplication>
#include <cmath>
#include <numbers>

using namespace aureon::media;
namespace {
// A fox-sized shape crossing a textured, unmoving background. Time counts frames.
StripFrame moment(double time, int noise = 0, int brighter = 0) {
    StripFrame frame(stripWidth * stripHeight * 3, 0);
    const double left = 14 + time * .8, bounce = 3 * std::sin(time * .35);
    for (int y = 0; y < stripHeight; ++y)
        for (int x = 0; x < stripWidth; ++x) {
            const double dx = (x - left) / 11, dy = (y - 32 - bounce) / 7;
            const double body = std::clamp((1 - dx * dx - dy * dy) * 3, 0., 1.);
            const double ground = 70 + 22 * std::sin(x * .5) * std::cos(y * .4);
            const double leg = std::abs(std::fmod(x - left + 60, 6) - 3) * 14;
            const int grain = noise ? int((unsigned(x * 7919 + y * 104729) * 2654435761u >> 16) %
                                          unsigned(2 * noise + 1)) - noise
                                    : 0;
            const std::array<double, 3> fox{190 - leg, 105 - leg / 2, 45};
            for (int c = 0; c < 3; ++c)
                frame[(y * stripWidth + x) * 3 + c] = char(std::clamp(
                    int(std::lround(ground * (1 - body) + fox[c] * body)) + grain + brighter, 0, 255));
        }
    return frame;
}
Strip moments(std::initializer_list<double> times, int noise = 0, int brighter = 0) {
    Strip strip;
    for (const auto time : times)
        strip.append(moment(time, noise, brighter));
    return strip;
}
Strip run(double from, double to, double step = 1, int noise = 0, int brighter = 0) {
    Strip strip;
    for (double time = from; time < to - 1e-9; time += step)
        strip.append(moment(time, noise, brighter));
    return strip;
}

void joins() {
    const auto tail = run(0, 24);
    check(motionSeam(tail, run(23, 60)).skip == 1, "A repeated start frame is dropped");
    check(motionSeam(tail, run(24, 60)).skip == 0, "A true next frame is kept");
    check(motionSeam(tail, run(20, 60)).skip == 4, "Frames that replay the last moments are dropped");
    check(motionSeam(tail, moments({23, 22, 21, 22, 23}) + run(24, 60)).skip == 5,
          "A step back after the start frame is dropped");
    check(motionSeam(tail, moments({23, 23, 23, 23}) + run(24, 60)).skip == 4,
          "A held start is dropped");
    // Generated pictures differ in grain and color from the footage they continue.
    check(motionSeam(tail, run(20, 60, 1, 5, 9)).skip == 4, "Grain and color do not hide a replay");
    // A subject that stops moving, or a locked-off shot, has nothing to skip.
    Strip still;
    for (int i = 0; i < 30; ++i)
        still.append(moment(23));
    check(motionSeam(tail, still).skip == 1, "Footage that comes to rest is kept");
    check(motionSeam(still, still).skip == 1, "Unmoving footage only drops its start frame");
    check(motionSeam({}, run(0, 9)).skip == 1 && motionSeam(tail, {}).skip == 0 &&
              motionSeam(tail, run(23, 24)).skip == 0,
          "Short footage never loses every frame");
}
void colors() {
    const auto tail = run(0, 24);
    const auto seam = motionSeam(tail, run(23, 40, 1, 0, 9));
    for (const auto& channel : seam.color)
        check(std::abs(channel.offset + channel.gain * 100 - 91) < 2.5, "Match the join’s brightness");
    const auto same = motionSeam(tail, run(23, 40));
    for (const auto& channel : same.color)
        check(channel.gain == 1 && channel.offset == 0, "Leave matching color alone");
    const auto wild = motionSeam(tail, run(23, 40, 1, 0, 120));
    for (const auto& channel : wild.color)
        check(channel.gain >= .85 && channel.gain <= 1.15 && std::abs(channel.offset) <= 18,
              "Never force a different scene to match");
}
void glitches() {
    check(findGlitches(run(0, 80)).isEmpty(), "Steady motion is clean");
    check(findGlitches(run(0, 80, 1, 4)).isEmpty(), "Grain is not a glitch");
    const auto back = findGlitches(run(0, 30) + run(26, 60));
    check(back.size() == 1 && back[0].kind == GlitchKind::StepBack && back[0].first == 30 &&
              back[0].count == 4,
          "Find a replayed stretch");
    const auto one = findGlitches(run(0, 30) + run(28, 60));
    check(one.size() == 1 && one[0].kind == GlitchKind::StepBack && one[0].first == 30 &&
              one[0].count == 2,
          "Find one step back and forward again");
    const auto held = findGlitches(run(0, 30) + moments({29, 29}) + run(30, 60));
    check(held.size() == 1 && held[0].kind == GlitchKind::Repeat && held[0].first == 30 &&
              held[0].count == 2,
          "Find a held frame");
    const auto flash = findGlitches(run(0, 30) + moments({30, 31}, 0, 90) + run(32, 60));
    check(flash.size() == 1 && flash[0].kind == GlitchKind::Flash && flash[0].first == 30 &&
              flash[0].count == 2,
          "Find a flash");
    // A pendulum slows before it turns. A subject that turns around is not a glitch.
    Strip swing;
    for (int i = 0; i < 96; ++i)
        swing.append(moment(20 + 12 * std::sin(i * 2 * std::numbers::pi / 40)));
    check(findGlitches(swing).isEmpty(), "Turning around is natural motion");
    // Film transferred to video repeats frames on a steady beat.
    Strip pulldown;
    for (int i = 0; i < 90; ++i)
        pulldown.append(moment(i * 4 / 5));
    check(findGlitches(pulldown).isEmpty(), "A steady cadence is not a glitch");
    Strip rest = run(0, 30);
    for (int i = 0; i < 20; ++i)
        rest.append(moment(29));
    check(findGlitches(rest).isEmpty(), "Coming to rest is not a held frame");
    // A cut inside a shot starts new material and is not a flash.
    check(findGlitches(run(0, 30) + run(0, 30, 1, 0, 90)).isEmpty(), "A cut is not a flash");
    check(findGlitches({}).isEmpty() && findGlitches(run(0, 3)).isEmpty(), "Short footage is safe");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        joins();
        colors();
        glitches();
    });
}

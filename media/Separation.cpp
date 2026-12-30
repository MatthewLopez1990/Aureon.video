#include "Codec.hpp"
#include "Sound.hpp"
#include "Spectrum.hpp"
#include <algorithm>
#include <deque>

namespace aureon::media {
namespace {
// Harmonic/percussive separation. A shared stereo mask keeps the phase and pan of each bin.
constexpr int radius = 8;
using Neighborhood = std::array<float, 2 * radius + 1>;
float median(Neighborhood& values) {
    std::nth_element(values.begin(), values.begin() + radius, values.end());
    return values[radius];
}
float harmonic(const std::deque<Frame>& stack, int k) {
    Neighborhood time, frequency;
    const auto& current = stack[radius].power;
    for (int j = 0; j <= 2 * radius; ++j) {
        time[j] = stack[j].power[k];
        frequency[j] = current[std::clamp(k + j - radius, 0, bins - 1)];
    }
    // Require a sustained peak above the neighboring noise floor. Leave broadband
    // ambience, attacks and isolated bursts mostly in the effects stem.
    const float floor = median(frequency);
    const float peak = std::max(0.f, median(time) - floor);
    return peak / (peak + 3.f * floor + 1.f);
}
void synthesize(const Transform& transform, std::deque<Frame>& stack, std::vector<float>& sum) {
    auto& frame = stack[radius];
    for (int k = 0; k < bins; ++k) {
        const float mask = harmonic(stack, k);
        for (auto& channel : frame.channel)
            channel[k] *= mask;
    }
    for (int c = 0; c < 2; ++c)
        transform.add(frame.channel[c], c, sum);
}
} // namespace

Stems splitSound(const QByteArray& pcm, const Work& work) {
    work.check();
    ensure(!pcm.isEmpty() && pcm.size() % 4 == 0, "Choose a clip with stereo sound.");
    Stems stems{QByteArray(pcm.size(), Qt::Uninitialized), QByteArray(pcm.size(), Qt::Uninitialized)};
    const Sample samples = pcm.size() / 4;
    static const Transform transform;
    std::deque<Frame> stack;
    std::vector<float> sum(window * 2);
    int reported = -1;
    for (Sample start = stride - window; start < samples; start += stride) {
        work.check();
        while (stack.size() < 2 * radius + 1) {
            auto offset = int(stack.size()) - radius;
            transform.analyze(stack.emplace_back(), pcm, start + offset * stride);
        }
        synthesize(transform, stack, sum);
        stack.pop_front();
        for (int i = 0; i < stride * 2; ++i) {
            const auto pos = start * 2 + i;
            if (pos < 0 || pos >= samples * 2)
                continue;
            const int value = qFromLittleEndian<qint16>(pcm.constData() + pos * 2);
            const int music = std::clamp(qRound(sum[i]), std::max(-32768, value - 32767),
                                         std::min(32767, value + 32768));
            qToLittleEndian(qint16(music), stems.music.data() + pos * 2);
            qToLittleEndian(qint16(value - music), stems.effects.data() + pos * 2);
        }
        std::move(sum.begin() + stride * 2, sum.end(), sum.begin());
        std::fill(sum.end() - stride * 2, sum.end(), 0.f);
        const auto percent = int(100 * start / samples);
        if (work.progress && start >= 0 && percent > reported) {
            reported = percent;
            work.progress(percent);
        }
    }
    return stems;
}
} // namespace aureon::media

#include "Codec.hpp"
#include "Sound.hpp"
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>

namespace aureon::media {
namespace {
// Harmonic/percussive separation. A shared stereo mask keeps the phase and pan of each bin.
constexpr int window = 2048, stride = window / 4, bins = window / 2 + 1, radius = 8;
using Complex = std::complex<float>;
using Spectrum = std::array<Complex, window>;
struct Frame {
    std::array<Spectrum, 2> channel;
    std::array<float, bins> power;
};
struct Transform {
    std::array<Complex, window / 2> roots;
    std::array<float, window> taper;
    Transform() {
        for (int i = 0; i < window / 2; ++i)
            roots[i] = std::polar(1.f, -2 * std::numbers::pi_v<float> * i / window);
        for (int i = 0; i < window; ++i)
            taper[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / window);
    }
    void fft(Spectrum& x, bool inverse) const {
        for (int i = 1, j = 0; i < window; ++i) {
            int bit = window / 2;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(x[i], x[j]);
        }
        for (int n = 2; n <= window; n *= 2)
            for (int start = 0; start < window; start += n)
                for (int i = 0; i < n / 2; ++i) {
                    auto w = roots[i * window / n];
                    auto a = x[start + i];
                    auto b = x[start + i + n / 2] * (inverse ? std::conj(w) : w);
                    x[start + i] = a + b;
                    x[start + i + n / 2] = a - b;
                }
    }
    void analyze(Frame& frame, const QByteArray& pcm, Sample first) const {
        for (int c = 0; c < 2; ++c) {
            auto& x = frame.channel[c];
            for (int i = 0; i < window; ++i) {
                const auto pos = first + i;
                x[i] = pos < 0 || pos >= pcm.size() / 4
                           ? 0.f
                           : taper[i] * qFromLittleEndian<qint16>(pcm.constData() + 4 * pos + c * 2);
            }
            fft(x, false);
        }
        for (int k = 0; k < bins; ++k)
            frame.power[k] = std::norm(frame.channel[0][k]) + std::norm(frame.channel[1][k]);
    }
};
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
        for (auto& channel : frame.channel) {
            channel[k] *= mask;
            if (k > 0 && k < window / 2)
                channel[window - k] = std::conj(channel[k]);
        }
    }
    for (int c = 0; c < 2; ++c) {
        auto& x = frame.channel[c];
        transform.fft(x, true);
        // Four overlapping sine windows have a squared sum of two.
        for (int i = 0; i < window; ++i)
            sum[2 * i + c] += x[i].real() * transform.taper[i] / (2 * window);
    }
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

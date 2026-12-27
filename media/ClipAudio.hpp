#pragma once
#include "core/edit/Sequence.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace aureon::media {
// One filter state per voice and channel. Coefficients use the RBJ audio EQ cookbook
// (unity shelf slope, Q=1 for the middle band) at the editor's fixed mix rate.
class Biquad {
    double b0, b1, b2, a1, a2;
    double x1[2]{}, x2[2]{};

  public:
    Biquad(int band, double db) {
        const double hz[] = {180, 1200, 6000};
        const double w = 2 * std::numbers::pi * hz[band] / sampleRate;
        const double a = std::pow(10., db / 40), c = std::cos(w);
        double a0;
        if (band == 1) {
            const double alpha = std::sin(w) / 2;
            b0 = 1 + alpha * a;
            b1 = -2 * c;
            b2 = 1 - alpha * a;
            a0 = 1 + alpha / a;
            a1 = -2 * c;
            a2 = 1 - alpha / a;
        } else {
            const double s = band == 0 ? 1 : -1;
            const double u = a + 1, v = a - 1, r = std::sqrt(2 * a) * std::sin(w);
            b0 = a * (u - s * v * c + r);
            b1 = 2 * a * (s * v - u * c);
            b2 = a * (u - s * v * c - r);
            a0 = u + s * v * c + r;
            a1 = -2 * (s * v + u * c);
            a2 = u + s * v * c - r;
        }
        b0 /= a0;
        b1 /= a0;
        b2 /= a0;
        a1 /= a0;
        a2 /= a0;
    }
    double process(int ch, double x) {
        const auto y = b0 * x + x1[ch];
        x1[ch] = b1 * x - a1 * y + x2[ch];
        x2[ch] = b2 * x - a2 * y;
        return y;
    }
};

class ClipAudio {
    struct Point {
        Sample time;
        double gain;
    };
    std::vector<Point> keys;
    std::vector<Biquad> filters;
    bool reduce = false;
    double envelope[2]{};
    size_t cursor = 0;

  public:
    ClipAudio(const Mix& mix, Rate rate, int start) {
        for (auto key : mix.volume)
            keys.push_back({rate.sampleAt(start + key.frame) - rate.sampleAt(start), key.gain});
        reduce = mix.reduceNoise;
        if (mix.bypass)
            return;
        for (int i = 0; i < 3; ++i)
            if (mix.eq[i])
                filters.emplace_back(i, mix.eq[i]);
    }
    float gain(Sample t) {
        if (keys.empty())
            return 1;
        while (cursor + 1 < keys.size() && keys[cursor + 1].time <= t)
            ++cursor;
        const auto& a = keys[cursor];
        if (t <= a.time || cursor + 1 == keys.size())
            return float(a.gain);
        const auto& b = keys[cursor + 1];
        return float(std::lerp(a.gain, b.gain, double(t - a.time) / (b.time - a.time)));
    }
    float filter(int ch, double value) {
        if (reduce) {
            auto& e = envelope[ch];
            e = std::max(std::abs(value), e * .9996);
            value *= std::clamp(e / 850., .16, 1.);
        }
        for (auto& f : filters)
            value = f.process(ch, value);
        return float(value);
    }
};
} // namespace aureon::media

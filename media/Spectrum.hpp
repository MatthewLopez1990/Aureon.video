#pragma once
#include "core/edit/Sequence.hpp"
#include <QByteArray>
#include <QtEndian>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <span>
#include <vector>

// Overlapping short spectra of 48 kHz stereo sound, and the way back.
namespace aureon::media {
constexpr int window = 2048, stride = window / 4, bins = window / 2 + 1;
using Complex = std::complex<float>;
using Spectrum = std::array<Complex, window>;
// The first half of the turns a transform of `size` steps through.
inline void setRoots(std::span<Complex> roots) {
    for (size_t i = 0; i < roots.size(); ++i)
        roots[i] = std::polar(1.f, -std::numbers::pi_v<float> * float(i) / float(roots.size()));
}
// In place, for any power of two. The way back is not scaled.
inline void fourier(std::span<Complex> x, std::span<const Complex> roots, bool inverse) {
    const size_t size = x.size();
    for (size_t i = 1, j = 0; i < size; ++i) {
        size_t bit = size / 2;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(x[i], x[j]);
    }
    for (size_t n = 2; n <= size; n *= 2)
        for (size_t start = 0; start < size; start += n)
            for (size_t i = 0; i < n / 2; ++i) {
                const auto w = roots[i * (size / n)];
                const auto a = x[start + i], b = x[start + i + n / 2] * (inverse ? std::conj(w) : w);
                x[start + i] = a + b;
                x[start + i + n / 2] = a - b;
            }
}
struct Frame {
    std::array<Spectrum, 2> channel;
    std::array<float, bins> power;
};
struct Transform {
    std::array<Complex, window / 2> roots;
    std::array<float, window> taper;
    Transform() {
        setRoots(roots);
        for (int i = 0; i < window; ++i)
            taper[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / window);
    }
    void fft(Spectrum& x, bool inverse) const { fourier(x, roots, inverse); }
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
    // Add one channel of a changed frame to the running sum. Only its first half needs to be set.
    void add(Spectrum& x, int c, std::vector<float>& sum) const {
        for (int k = 1; k < window / 2; ++k)
            x[window - k] = std::conj(x[k]);
        fft(x, true);
        // Four overlapping sine windows have a squared sum of two.
        for (int i = 0; i < window; ++i)
            sum[2 * i + c] += x[i].real() * taper[i] / (2 * window);
    }
};
} // namespace aureon::media

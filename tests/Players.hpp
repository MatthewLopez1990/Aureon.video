#pragma once
#include "Talker.hpp"
#include "media/Orchestra.hpp"

// A slow tune over long chords, played by the orchestra in the app.
inline QByteArray tune(double seconds, double loud = .5, double up = 0) {
    aureon::media::Player strings{"strings", {}, loud, .2}, cello{"cello", {}, loud, -.2}, felt{"felt", {}, loud, 0};
    static const std::array<double, 4> roots{50, 46, 53, 48};
    for (int bar = 0; bar * 2 < seconds; ++bar) {
        const double root = roots[size_t(bar % 4)] + up;
        cello.tones.push_back({bar * 2., 2.2, root - 12, .6});
        for (double step : {0., 7., 16.})
            strings.tones.push_back({bar * 2., 2.2, root + step + 12, .5});
        for (int k = 0; k < 4; ++k)
            felt.tones.push_back({bar * 2 + k * .5, .6, root + 12 + std::array{0, 7, 12, 16}[size_t(k)], .6});
    }
    return aureon::media::perform({strings, cello, felt}, seconds, .5);
}
// How much quieter one sound is inside a mix than it was alone, in dB.
inline double gone(const QByteArray& sound, const QByteArray& mix) {
    const aureon::Sample from = aureon::sampleRate, to = sound.size() / 4 - aureon::sampleRate;
    return levelOf(sound, from, to) - levelOf(mix, from, to) - 20 * std::log10(likeness(mix, sound, from, to));
}

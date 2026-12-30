#pragma once
#include "core/edit/Sequence.hpp"
#include <QByteArray>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

// Someone speaking, simply: a buzzing tone at the pitch of a voice, opening and closing like syllables.
inline QByteArray talk(double seconds, double pitch, double loud = .2) {
    using namespace aureon;
    const auto count = Sample(std::llround(seconds * sampleRate));
    QByteArray pcm(count * 4, Qt::Uninitialized);
    for (Sample i = 0; i < count; ++i) {
        const double t = double(i) / sampleRate, turn = 2 * std::numbers::pi * pitch * t;
        double x = 0;
        for (int h = 1; h * pitch < 4000; ++h)
            x += std::sin(h * turn + h * h) / h;
        const double open = std::pow(std::sin(std::numbers::pi * 4 * t), 2);
        const auto value = qint16(std::clamp(32767 * loud * .6 * x * open, -32767., 32767.));
        qToLittleEndian(value, pcm.data() + i * 4);
        qToLittleEndian(value, pcm.data() + i * 4 + 2);
    }
    return pcm;
}
// The place it was recorded in: steady wind, different every moment and never repeating.
inline QByteArray wind(double seconds, double loud = .02, unsigned seed = 1) {
    using namespace aureon;
    std::mt19937 random(seed);
    std::normal_distribution<double> spread(0, loud);
    QByteArray pcm(Sample(std::llround(seconds * sampleRate)) * 4, Qt::Uninitialized);
    double soft = 0;
    for (qsizetype i = 0; i < pcm.size(); i += 4) {
        soft = .7 * soft + .3 * spread(random);
        const auto value = qint16(std::clamp(32767 * 2.4 * soft, -32767., 32767.));
        qToLittleEndian(value, pcm.data() + i);
        qToLittleEndian(value, pcm.data() + i + 2);
    }
    return pcm;
}
inline QByteArray mixed(QByteArray under, const QByteArray& over, aureon::Sample at = 0) {
    for (qsizetype i = 0; i + 1 < over.size() && at * 4 + i + 1 < under.size(); i += 2) {
        auto* place = under.data() + at * 4 + i;
        const int sum = qFromLittleEndian<qint16>(place) + qFromLittleEndian<qint16>(over.constData() + i);
        qToLittleEndian(qint16(std::clamp(sum, -32768, 32767)), place);
    }
    return under;
}
// The level of a stretch in dB.
inline double levelOf(const QByteArray& pcm, aureon::Sample from, aureon::Sample to) {
    double power = 0;
    for (auto i = from * 2; i < to * 2; ++i)
        power += std::pow(qFromLittleEndian<qint16>(pcm.constData() + i * 2) / 32768., 2);
    return 10 * std::log10(power / double(2 * (to - from)) + 1e-12);
}
// How much one sound follows another, from 0 to 1.
inline double likeness(const QByteArray& a, const QByteArray& b, aureon::Sample from, aureon::Sample to) {
    double both = 0, one = 0, two = 0;
    for (auto i = from * 2; i < to * 2; ++i) {
        const double x = qFromLittleEndian<qint16>(a.constData() + i * 2), y = qFromLittleEndian<qint16>(b.constData() + i * 2);
        both += x * y;
        one += x * x;
        two += y * y;
    }
    return std::abs(both) / std::sqrt(one * two + 1);
}

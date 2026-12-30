#include "Voice.hpp"
#include "Codec.hpp"
#include "Spectrum.hpp"
#include <algorithm>
#include <random>

namespace aureon::media {
namespace {
Sample lengthOf(const QByteArray& pcm) {
    return pcm.size() / 4;
}
float at(const QByteArray& pcm, Sample i, int channel) {
    return i < 0 || i >= lengthOf(pcm) ? 0.f : float(qFromLittleEndian<qint16>(pcm.constData() + i * 4 + channel * 2));
}
void put(QByteArray& pcm, Sample i, int channel, float value) {
    qToLittleEndian(qint16(std::clamp(qRound(value), -32768, 32767)), pcm.data() + i * 4 + channel * 2);
}
float middle(std::vector<float>& values) {
    const auto half = values.begin() + std::ptrdiff_t(values.size() / 2);
    std::ranges::nth_element(values, half);
    return *half;
}

// Pitch is read at 8 kHz, forty milliseconds at a time.
constexpr int coarse = 6, pitchRate = sampleRate / coarse, reading = pitchRate / 25;
constexpr int shortest = pitchRate / 400, longest = pitchRate / 65;
double pitchAt(const std::vector<float>& sound, size_t first) {
    std::array<double, longest + 2> match{};
    double best = 0;
    for (int lag = shortest - 1; lag <= longest + 1; ++lag) {
        double both = 0, one = 1, two = 1;
        for (int i = 0; i < reading; ++i) {
            const double x = sound[first + size_t(i)], y = sound[first + size_t(i + lag)];
            both += x * y;
            one += x * x;
            two += y * y;
        }
        match[size_t(lag)] = both / std::sqrt(one * two);
        best = std::max(best, match[size_t(lag)]);
    }
    constexpr double voiced = .6, nearlyBest = .93; // Twice the true period matches just as well.
    if (best < voiced)
        return 0;
    for (size_t lag = shortest; lag <= longest; ++lag)
        if (match[lag] >= best * nearlyBest && match[lag] >= match[lag - 1] && match[lag] >= match[lag + 1]) {
            const double a = match[lag - 1], b = match[lag], c = match[lag + 1];
            const double bend = a - 2 * b + c;
            return pitchRate / (double(lag) + (bend < 0 ? .5 * (a - c) / bend : 0));
        }
    return 0;
}

struct Place {
    std::array<std::array<float, bins>, 2> level; // Its steady power, by channel.
};
// What a place sounds like on its own: the usual level of every frequency where nobody speaks. Without such
// a stretch, the quietest moments between words have to do.
Place listen(const Transform& transform, const QByteArray& pcm, const std::vector<Moment>& lines, const Work& work) {
    constexpr Sample apart = stride * 2;
    constexpr size_t enough = 12, most = 1500;
    std::vector<Sample> quiet, all;
    for (Sample first = 0; first + window <= lengthOf(pcm); first += apart) {
        all.push_back(first);
        if (std::ranges::none_of(lines, [&](Moment m) { return first < m.end + stride && m.first - stride < first + window; }))
            quiet.push_back(first);
    }
    const bool alone = quiet.size() >= enough;
    auto& chosen = alone ? quiet : all;
    const size_t step = chosen.size() / most + 1;
    std::array<std::vector<std::vector<float>>, 2> seen;
    for (auto& channel : seen)
        channel.resize(bins);
    Frame frame;
    for (size_t i = 0; i < chosen.size(); i += step) {
        work.check();
        transform.analyze(frame, pcm, chosen[i]);
        for (size_t c = 0; c < 2; ++c)
            for (size_t k = 0; k < bins; ++k)
                seen[c][k].push_back(std::norm(frame.channel[c][k]));
    }
    // Steady noise is below its average half of the time, and below a fifth of it a fifth of the time.
    const double part = alone ? .5 : .2;
    Place place{};
    for (size_t c = 0; c < 2; ++c)
        for (size_t k = 0; k < bins; ++k)
            if (auto& values = seen[c][k]; !values.empty()) {
                const auto mark = values.begin() + std::ptrdiff_t(double(values.size() - 1) * part);
                std::ranges::nth_element(values, mark);
                place.level[c][k] = float(*mark / -std::log(1 - part));
            }
    return place;
}
} // namespace

double pitchOf(const QByteArray& pcm) {
    std::vector<float> sound(size_t(lengthOf(pcm) / coarse));
    double power = 0;
    for (size_t i = 0; i < sound.size(); ++i) {
        for (int j = 0; j < coarse; ++j)
            for (int c = 0; c < 2; ++c)
                sound[i] += at(pcm, Sample(i) * coarse + j, c) / (2 * coarse);
        power += sound[i] * sound[i];
    }
    if (sound.empty())
        return 0;
    const double usual = power / double(sound.size());
    std::vector<float> heard;
    for (size_t first = 0; first + reading + longest + 2 < sound.size(); first += reading / 2) {
        double loud = 0;
        for (size_t i = first; i < first + reading; ++i)
            loud += sound[i] * sound[i];
        if (loud / reading < std::max(9., usual * .3))
            continue;
        if (const double pitch = pitchAt(sound, first); pitch > 0)
            heard.push_back(float(pitch));
    }
    constexpr size_t fewest = 6;
    return heard.size() < fewest ? 0 : middle(heard);
}

Moment wholeLine(const QByteArray& voice, Moment line, Moment limit) {
    constexpr Sample block = sampleRate / 100, breath = 20, most = 100; // Blocks of 10 ms.
    constexpr double faint = 3e-5;                                      // 45 dB below the loudest moment of the line.
    const auto power = [&](Sample b) {
        double sum = 0;
        for (Sample i = b * block; i < (b + 1) * block; ++i)
            sum += std::pow(at(voice, i, 0), 2) + std::pow(at(voice, i, 1), 2);
        return sum;
    };
    double loudest = 0;
    for (auto b = line.first / block; b < line.end / block; ++b)
        loudest = std::max(loudest, power(b));
    if (loudest < double(block))
        return line;
    // Goes on from an edge for as long as the voice does, across the short gaps inside words.
    const auto reach = [&](Sample from, int step) {
        Sample last = 0;
        for (Sample n = 1; n <= std::min(most, last + breath); ++n)
            if (power(from + step * n) > loudest * faint)
                last = n;
        return last * block;
    };
    const auto before = reach(line.first / block, -1), after = reach(line.end / block - 1, 1);
    return {std::min(line.first, std::max(limit.first, line.first - before)), std::max(line.end, std::min(limit.end, line.end + after))};
}

QByteArray withoutVoice(const QByteArray& pcm, const QByteArray& voice, const std::vector<Moment>& lines, const Work& work) {
    work.check();
    ensure(pcm.size() == voice.size() && pcm.size() % 4 == 0, "The voice and its recording have different lengths.");
    if (lines.empty())
        return pcm;
    constexpr Sample ease = 2400; // 50 ms
    static const Transform transform;
    const auto place = listen(transform, pcm, lines, work);
    auto result = pcm;
    std::mt19937 chance(1);
    std::uniform_real_distribution<float> anyPhase(0, 2 * std::numbers::pi_v<float>);
    for (const auto line : lines) {
        const auto first = std::max<Sample>(0, line.first), end = std::min(lengthOf(pcm), line.end);
        std::vector<float> sum(window * 2);
        std::array<Frame, 3> spoken; // The voice just before, during and after each frame.
        Frame frame;
        const Sample start = first - window + stride;
        for (int i = 1; i < 3; ++i)
            transform.analyze(spoken[size_t(i)], voice, start + (i - 2) * stride);
        for (Sample now = start; now < end; now += stride) {
            work.check();
            spoken[0] = spoken[1];
            spoken[1] = spoken[2];
            transform.analyze(spoken[2], voice, now + stride);
            transform.analyze(frame, pcm, now);
            for (int k = 0; k <= window / 2; ++k) {
                float loudest = 0;
                for (const auto& near : spoken)
                    for (int j = std::max(0, k - 1); j <= std::min(bins - 1, k + 1); ++j)
                        loudest = std::max(loudest, near.power[size_t(j)]);
                // Lifting a voice always leaves some of it behind, so take out twice what was found.
                const float keep = std::max(0.f, 1 - 2 * loudest / (frame.power[size_t(k)] + 1));
                // Frames of random phase add up to a quarter of the power that matching ones do.
                const auto turn = std::polar(2 * std::sqrt(1 - keep), anyPhase(chance));
                for (size_t c = 0; c < 2; ++c)
                    frame.channel[c][size_t(k)] = frame.channel[c][size_t(k)] * std::sqrt(keep) +
                                                  turn * std::sqrt(place.level[c][size_t(k)]);
            }
            for (int c = 0; c < 2; ++c)
                transform.add(frame.channel[size_t(c)], c, sum);
            for (int i = 0; i < stride; ++i) {
                const auto pos = now + i;
                if (pos < first || pos >= end)
                    continue;
                const float in = pos < ease && !first ? 1 : float(pos - first) / ease;
                const float out = end == lengthOf(pcm) ? 1 : float(end - pos) / ease;
                const float amount = std::min({1.f, in, out});
                for (int c = 0; c < 2; ++c)
                    put(result, pos, c, std::lerp(at(pcm, pos, c), sum[size_t(2 * i + c)], amount));
            }
            std::move(sum.begin() + stride * 2, sum.end(), sum.begin());
            std::fill(sum.end() - stride * 2, sum.end(), 0.f);
        }
    }
    return result;
}
#ifndef Q_OS_MACOS
bool canLiftVoices() {
    return false;
}
QByteArray liftVoice(const QByteArray&, const Work&) {
    ensure(false, "Telling voices from other sound needs macOS.");
    return {};
}
#endif
} // namespace aureon::media

#include "Sound.hpp"
#include "Codec.hpp"
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace aureon::media {
namespace {
constexpr int hop = 960;    // 20 ms between overlapping 40 ms windows.
constexpr int search = 480; // Look 10 ms either way for the best matching waveform.
constexpr int reading = sampleRate / levelsPerSecond;

class Source {
  public:
    explicit Source(const QByteArray& pcm) : data(pcm.constData()), size(pcm.size() / 4) {}
    float at(Sample i, int channel) const {
        return i < 0 || i >= size ? 0.f : float(qFromLittleEndian<qint16>(data + i * 4 + channel * 2));
    }
    float mono(Sample i) const { return at(i, 0) + at(i, 1); }

  private:
    const char* data;
    Sample size;
};
double likeness(const Source& sound, Sample a, Sample b, int step) {
    double cross = 0, energy = 1;
    for (int i = 0; i < hop; i += step) {
        const double x = sound.mono(a + i), y = sound.mono(b + i);
        cross += x * y;
        energy += y * y;
    }
    return cross / std::sqrt(energy);
}
// Waveform-similarity overlap-add: pick the nearby window that best continues the last one.
Sample align(const Source& sound, Sample natural, Sample nominal) {
    Sample best = nominal;
    double score = likeness(sound, natural, nominal, 4);
    const auto consider = [&](Sample candidate, int step) {
        const double value = likeness(sound, natural, candidate, step);
        if (value > score) {
            score = value;
            best = candidate;
        }
    };
    for (int offset = -search; offset <= search; offset += 12)
        consider(nominal + offset, 4);
    const auto coarse = best;
    for (int offset = -11; offset <= 11; ++offset)
        consider(coarse + offset, 4);
    return best;
}
} // namespace

QByteArray stretch(const QByteArray& pcm, int speed, Sample first, Sample count) {
    const Source sound(pcm);
    QByteArray result(count * 4, Qt::Uninitialized);
    std::array<float, hop> rise;
    for (int i = 0; i < hop; ++i)
        rise[size_t(i)] = float(.5 - .5 * std::cos(std::numbers::pi * (i + .5) / hop));
    Sample position = first * speed / 100;
    std::array<float, hop * 2> tail{};
    for (int i = 0; i < hop; ++i)
        for (int c = 0; c < 2; ++c)
            tail[size_t(i * 2 + c)] = sound.at(position + i, c) * (1 - rise[size_t(i)]);
    auto* out = result.data();
    for (Sample start = 0; start < count; start += hop) {
        if (start > 0)
            position = align(sound, position + hop, (first + start) * speed / 100);
        for (int i = 0; i < hop; ++i)
            for (int c = 0; c < 2; ++c) {
                auto& previous = tail[size_t(i * 2 + c)];
                const float weight = rise[size_t(i)];
                const float value = previous + sound.at(position + i, c) * weight;
                previous = sound.at(position + hop + i, c) * (1 - weight);
                if (start + i < count)
                    qToLittleEndian(qint16(qBound(-32768, qRound(value), 32767)),
                                    out + (start + i) * 4 + c * 2);
            }
    }
    return result;
}

namespace {
QByteArray reverseStereo(const QByteArray& pcm) {
    const Sample frames = pcm.size() / 4;
    QByteArray out(frames * 4, Qt::Uninitialized);
    const char* src = pcm.constData();
    char* dst = out.data();
    for (Sample i = 0; i < frames; ++i)
        std::copy_n(src + (frames - 1 - i) * 4, 4, dst + i * 4);
    return out;
}
Sample alignInWindow(const Source& sound, Sample reference, Sample winStart, Sample winEnd) {
    if (winEnd <= winStart)
        return winStart;
    Sample best = winStart;
    double score = -1e18;
    const auto consider = [&](Sample candidate) {
        if (candidate < winStart || candidate > winEnd)
            return;
        const double value = likeness(sound, reference, candidate, 4);
        if (value > score) {
            score = value;
            best = candidate;
        }
    };
    for (Sample c = winStart; c <= winEnd; c += 12)
        consider(c);
    const Sample coarse = best;
    for (Sample c = coarse - 11; c <= coarse + 11; ++c)
        consider(c);
    return best;
}
QByteArray extendTail(const QByteArray& pcm, Sample extraSamples, const Work& work) {
    const Sample orig = pcm.size() / 4;
    QByteArray out(orig * 4 + extraSamples * 4, 0);
    std::copy_n(pcm.constData(), orig * 4, out.data());
    if (orig < 2 * hop)
        return out;
    const Source sound(pcm);
    const Sample winStart = std::max<Sample>(0, orig - sampleRate * 3 / 2);
    const Sample winEnd = orig - 2 * hop;
    if (winEnd <= winStart)
        return out;
    std::array<float, hop> rise;
    for (int i = 0; i < hop; ++i)
        rise[size_t(i)] = float(.5 - .5 * std::cos(std::numbers::pi * (i + .5) / hop));
    Sample pos = alignInWindow(sound, orig - hop, winStart, winEnd);
    std::array<float, hop * 2> tail{};
    for (int i = 0; i < hop; ++i)
        for (int c = 0; c < 2; ++c)
            tail[size_t(i * 2 + c)] = sound.at(pos + hop + i, c) * (1 - rise[size_t(i)]);
    char* dst = out.data() + orig * 4;
    Sample readFrom = pos + hop;
    for (Sample start = 0; start < extraSamples; start += hop) {
        work.check();
        if (start > 0) {
            Sample nominal = readFrom + hop;
            if (nominal > winEnd)
                nominal = winStart + ((nominal - winStart) % std::max<Sample>(1, winEnd - winStart));
            const Sample localLo = std::max(winStart, nominal - search);
            const Sample localHi = std::min(winEnd, nominal + search);
            readFrom = alignInWindow(sound, readFrom, localLo, localHi);
        }
        for (int i = 0; i < hop; ++i)
            for (int c = 0; c < 2; ++c) {
                auto& previous = tail[size_t(i * 2 + c)];
                const float w = rise[size_t(i)];
                const float value =
                    start == 0 ? sound.at(readFrom + i, c) : previous + sound.at(readFrom + i, c) * w;
                previous = sound.at(readFrom + hop + i, c) * (1 - w);
                if (start + i < extraSamples)
                    qToLittleEndian(qint16(qBound(-32768, qRound(value), 32767)),
                                    dst + (start + i) * 4 + c * 2);
            }
    }
    return out;
}
} // namespace

QByteArray extendAudio(const QByteArray& pcm, Sample extraSamples, bool atStart, const Work& work) {
    work.check();
    if (extraSamples <= 0)
        return pcm;
    if (!atStart)
        return extendTail(pcm, extraSamples, work);
    return reverseStereo(extendTail(reverseStereo(pcm), extraSamples, work));
}

QByteArray stitchAudioExtension(const QByteArray& original, const QByteArray& extension,
                                Sample extraSamples, bool atStart) {
    if (extraSamples <= 0)
        return original;
    const Sample origFrames = original.size() / 4;
    const Sample extFrames = extension.size() / 4;
    QByteArray piece(extraSamples * 4, 0);
    if (extFrames > 0) {
        const char* src = extension.constData();
        char* dst = piece.data();
        for (Sample i = 0; i < extraSamples; ++i)
            std::copy_n(src + (i % extFrames) * 4, 4, dst + i * 4);
    }
    const Sample totalFrames = origFrames + extraSamples;
    QByteArray out(totalFrames * 4, 0);
    const char* a = atStart ? piece.constData() : original.constData();
    const char* b = atStart ? original.constData() : piece.constData();
    const Sample split = atStart ? extraSamples : origFrames;
    std::copy_n(a, split * 4, out.data());
    std::copy_n(b, (totalFrames - split) * 4, out.data() + split * 4);
    const Sample fade = std::min<Sample>({3840, split, totalFrames - split});
    if (fade > 1) {
        const Sample half = fade / 2;
        constexpr double quarter = std::numbers::pi / 2;
        const Source sa(atStart ? piece : original);
        const Source sb(atStart ? original : piece);
        char* dst = out.data();
        for (Sample k = 0; k < fade; ++k) {
            const Sample outIdx = split - half + k;
            const double t = double(k) / double(fade - 1);
            const float ga = float(std::cos(quarter * t));
            const float gb = float(std::sin(quarter * t));
            const Sample idxA = std::clamp<Sample>(split - half + k, 0, split - 1);
            const Sample idxB = std::clamp<Sample>(k - half, 0, (totalFrames - split) - 1);
            for (int c = 0; c < 2; ++c) {
                const float v = sa.at(idxA, c) * ga + sb.at(idxB, c) * gb;
                qToLittleEndian(qint16(qBound(-32768, qRound(v), 32767)), dst + outIdx * 4 + c * 2);
            }
        }
    }
    return out;
}

double momentary(const QByteArray& pcm, Sample start, Sample end) {
    // ITU-R BS.1770 K-weighting at 48 kHz. Prime the filters before the
    // 400 ms window so seeking does not introduce a step into the reading.
    struct Section {
        double b0, b1, b2, a1, a2, s1 = 0, s2 = 0;
        double next(double x) {
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return y;
        }
    };
    start = std::max<Sample>(0, start);
    end = std::min<Sample>(pcm.size() / 4, end);
    if (start >= end)
        return -96;
    const auto first = std::max(start, end - 19200);
    double energy = 0;
    for (int channel = 0; channel < 2; ++channel) {
        Section shelf{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241,
                      .73248077421585};
        Section high{1, -2, 1, -1.99004745483398, .99007225036621};
        for (auto i = std::max(start, first - 4800); i < end; ++i) {
            const auto x = qFromLittleEndian<qint16>(pcm.constData() + 4 * i + channel * 2) / 32768.;
            const double y = high.next(shelf.next(x));
            if (i >= first)
                energy += y * y;
        }
    }
    return std::max(-96., -.691 + 10 * std::log10(energy / 19200 + 1e-12));
}
namespace {
double kWeightedMeanSquare(const QByteArray& pcm, Sample start, Sample end, std::vector<double>& blocks) {
    struct Section {
        double b0, b1, b2, a1, a2, s1 = 0, s2 = 0;
        double next(double x) {
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return y;
        }
    };
    const Sample total = pcm.size() / 4;
    start = std::clamp<Sample>(start, 0, total);
    end = std::clamp<Sample>(end, start, total);
    const Sample span = end - start;
    if (span < 480)
        return 0.0;
    std::vector<double> energy(size_t(span), 0.0);
    for (int ch = 0; ch < 2; ++ch) {
        Section shelf{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241,
                      .73248077421585};
        Section high{1, -2, 1, -1.99004745483398, .99007225036621};
        const Sample primeFrom = std::max<Sample>(0, start - 4800);
        for (Sample i = primeFrom; i < end; ++i) {
            const double x =
                qFromLittleEndian<qint16>(pcm.constData() + 4 * i + ch * 2) / 32768.;
            const double y = high.next(shelf.next(x));
            if (i >= start)
                energy[size_t(i - start)] += y * y;
        }
    }
    // Prefix sums for O(N) 400 ms blocks stepped by 100 ms.
    std::vector<double> prefix(energy.size() + 1, 0.0);
    for (size_t i = 0; i < energy.size(); ++i)
        prefix[i + 1] = prefix[i] + energy[i];
    constexpr Sample win = 19200; // 400 ms
    constexpr Sample hop = 4800;  // 100 ms
    if (span < win) {
        const double mean = prefix.back() / double(span);
        blocks.push_back(mean);
        return mean;
    }
    for (Sample pos = 0; pos + win <= span; pos += hop) {
        const double mean = (prefix[size_t(pos + win)] - prefix[size_t(pos)]) / double(win);
        blocks.push_back(mean);
    }
    return 0.0;
}
double toLufs(double meanSquare) {
    return meanSquare <= 1e-12 ? -96.0 : std::max(-96.0, -.691 + 10.0 * std::log10(meanSquare));
}
double windowRmsDb(const Source& sound, Sample start, Sample end) {
    if (end <= start)
        return -96.0;
    double sum = 0.0;
    for (Sample i = start; i < end; ++i)
        for (int c = 0; c < 2; ++c) {
            const double v = double(sound.at(i, c)) / 32768.0;
            sum += v * v;
        }
    const double mean = sum / double(2 * (end - start));
    return mean <= 1e-12 ? -96.0 : std::max(-96.0, 10.0 * std::log10(mean));
}
void writeWavFile(const QString& path, const QByteArray& pcm) {
    QFile file(path);
    ensure(file.open(QIODevice::WriteOnly), "Could not write leveled audio.");
    auto le32 = [&](quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        file.write(b, 4);
    };
    auto le16 = [&](quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        file.write(b, 2);
    };
    const quint32 dataBytes = quint32(pcm.size());
    file.write("RIFF", 4);
    le32(36 + dataBytes);
    file.write("WAVEfmt ", 8);
    le32(16);
    le16(1);
    le16(2);
    le32(sampleRate);
    le32(sampleRate * 4);
    le16(4);
    le16(16);
    file.write("data", 4);
    le32(dataBytes);
    ensure(file.write(pcm) == pcm.size() && file.flush(), "Not enough space for leveled audio.");
}
bool runSoundFfmpeg(const QStringList& args, const Work& work) {
    QProcess proc;
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(encoder(), QStringList{"-nostdin", "-hide_banner", "-v", "error", "-y"} + args);
    if (!proc.waitForStarted(5000))
        return false;
    QElapsedTimer timer;
    timer.start();
    while (proc.state() != QProcess::NotRunning) {
        if (work.cancelled && work.cancelled->load()) {
            proc.kill();
            proc.waitForFinished(3000);
            work.check();
        }
        proc.waitForFinished(100);
        if (timer.elapsed() >= 120000) {
            proc.kill();
            proc.waitForFinished(3000);
            return false;
        }
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}
} // namespace

double integratedLoudness(const QByteArray& pcm, Sample start, Sample end) {
    std::vector<double> blocks;
    kWeightedMeanSquare(pcm, start, end, blocks);
    if (blocks.empty())
        return -96.0;
    // BS.1770-4 absolute gate at -70 LUFS.
    double absSum = 0.0;
    int absCount = 0;
    for (double m : blocks)
        if (toLufs(m) > -70.0) {
            absSum += m;
            ++absCount;
        }
    if (!absCount)
        return -96.0;
    const double relGate = toLufs(absSum / absCount) - 10.0;
    double relSum = 0.0;
    int relCount = 0;
    for (double m : blocks)
        if (toLufs(m) > -70.0 && toLufs(m) > relGate) {
            relSum += m;
            ++relCount;
        }
    return relCount ? toLufs(relSum / relCount) : -96.0;
}

std::array<double, 3> toneOf(const QByteArray& pcm) {
    // Two gentle slopes in a row on each side of a part.
    struct Slope {
        double pass, one = 0, two = 0;
        explicit Slope(double hz) : pass(1 - std::exp(-2 * std::numbers::pi * hz / sampleRate)) {}
        double under(double x) {
            one += (x - one) * pass;
            two += (one - two) * pass;
            return two;
        }
    };
    Slope low(250), from(700), to(2500), high(5000), edge(5000);
    std::array<double, 3> power{};
    double whole = 0;
    const Source sound(pcm);
    for (Sample i = 0; i < pcm.size() / 4; ++i) {
        const double x = (double(sound.at(i, 0)) + sound.at(i, 1)) / 2;
        const double bass = low.under(x), middle = to.under(x) - from.under(x);
        double air = x - high.under(x);
        air -= edge.under(air);
        whole += x * x;
        power[0] += bass * bass;
        power[1] += middle * middle;
        power[2] += air * air;
    }
    std::array<double, 3> tone{};
    if (whole > 0)
        for (size_t band = 0; band < 3; ++band)
            tone[band] = 10 * std::log10(power[band] / whole + 1e-9);
    return tone;
}

QByteArray levelAudioPcm(const QByteArray& pcm, double targetLufs, double maxBoostDb, double maxCutDb) {
    const Sample total = pcm.size() / 4;
    if (total < 480)
        return pcm;
    const double integrated = integratedLoudness(pcm, 0, total);
    if (integrated < -58.0)
        return pcm;

    // 250 ms RMS windows stepped by 125 ms for smooth intra-clip drop-off riding.
    constexpr Sample win = 12000;
    constexpr Sample hop = 6000;
    const Source sound(pcm);
    const size_t nWin = size_t(std::max<Sample>(1, (total + hop - 1) / hop));
    std::vector<double> winDb(nWin, -96.0);
    std::vector<double> activeDb;
    for (size_t k = 0; k < nWin; ++k) {
        const Sample s0 = Sample(k) * hop;
        const Sample s1 = std::min(total, s0 + win);
        winDb[k] = windowRmsDb(sound, s0, s1);
        if (winDb[k] > -50.0 && winDb[k] > integrated - 24.0)
            activeDb.push_back(winDb[k]);
    }

    std::vector<double> rideDb(nWin, 0.0);
    if (activeDb.size() >= 2) {
        std::ranges::sort(activeDb);
        const double refDb = activeDb[std::min(activeDb.size() - 1, activeDb.size() * 3 / 4)];
        double held = 0.0;
        for (size_t k = 0; k < nWin; ++k) {
            double desired = held;
            if (winDb[k] > -50.0 && winDb[k] > integrated - 24.0)
                desired = std::clamp((refDb - winDb[k]) * 0.85, -4.0, 10.0);
            else
                desired = held * 0.7; // Decay back toward unity in silence so noise never pumps.
            const double alpha = desired > held ? 0.35 : 0.22;
            held += (desired - held) * alpha;
            rideDb[k] = held;
        }
        // Symmetric smoothing pass so transitions stay click-free and natural.
        std::vector<double> smooth(nWin, 0.0);
        for (size_t k = 0; k < nWin; ++k) {
            const size_t lo = k > 1 ? k - 1 : 0;
            const size_t hi = std::min(nWin - 1, k + 1);
            double acc = 0.0;
            for (size_t j = lo; j <= hi; ++j)
                acc += rideDb[j];
            smooth[k] = acc / double(hi - lo + 1);
        }
        rideDb = std::move(smooth);
    }

    // Apply intra-clip rider in float domain first, then measure exact makeup gain.
    std::vector<float> buf(size_t(total) * 2, 0.0f);
    QByteArray riddenPcm(total * 4, Qt::Uninitialized);
    for (Sample i = 0; i < total; ++i) {
        const double pos = double(i) / double(hop);
        const size_t idx0 = std::min(nWin - 1, size_t(pos));
        const size_t idx1 = std::min(nWin - 1, idx0 + 1);
        const double frac = std::clamp(pos - double(idx0), 0.0, 1.0);
        const double gainDb = rideDb[idx0] + (rideDb[idx1] - rideDb[idx0]) * frac;
        const float g = float(std::pow(10.0, gainDb / 20.0));
        for (int c = 0; c < 2; ++c) {
            const float v = (sound.at(i, c) / 32768.0f) * g;
            buf[size_t(i) * 2 + size_t(c)] = v;
            qToLittleEndian(qint16(std::clamp(int(std::lround(v * 32768.0f)), -32768, 32767)),
                            riddenPcm.data() + i * 4 + c * 2);
        }
    }

    const double afterRide = integratedLoudness(riddenPcm, 0, total);
    const double makeupDb =
        afterRide > -58.0 ? std::clamp(targetLufs - afterRide, -maxCutDb, maxBoostDb) : 0.0;
    const float makeup = float(std::pow(10.0, makeupDb / 20.0));
    for (float& s : buf)
        s *= makeup;

    // Lookahead peak limiter targeting -1.5 dBFS (0.8414) to prevent clipping cleanly.
    constexpr float ceiling = 0.8414f;
    constexpr Sample lookahead = 240; // 5 ms
    float env = 1.0f;
    QByteArray out(total * 4, Qt::Uninitialized);
    for (Sample i = 0; i < total; ++i) {
        float peak = 0.0f;
        const Sample end = std::min(total, i + lookahead);
        for (Sample j = i; j < end; ++j)
            peak = std::max({peak, std::abs(buf[size_t(j) * 2]), std::abs(buf[size_t(j) * 2 + 1])});
        const float needed = peak > ceiling ? ceiling / peak : 1.0f;
        env = needed < env ? needed : env + (1.0f - env) * 0.002f;
        for (int c = 0; c < 2; ++c) {
            const float v = std::clamp(buf[size_t(i) * 2 + size_t(c)] * env, -ceiling, ceiling);
            qToLittleEndian(qint16(std::lround(v * 32767.0f)), out.data() + i * 4 + c * 2);
        }
    }
    return out;
}

std::vector<VolumeKey> planClipLeveling(const QByteArray& pcm, Sample first, Sample end, Rate rate,
                                        int audioSpeed, double& clipGainOut, double targetLufs) {
    clipGainOut = 1.0;
    const Sample total = pcm.size() / 4;
    const Sample s0 = std::clamp<Sample>(first, 0, total);
    const Sample s1 = std::clamp<Sample>(end, s0, total);
    if (s1 - s0 < 480)
        return {};
    const double integrated = integratedLoudness(pcm, s0, s1);
    if (integrated < -58.0)
        return {};

    clipGainOut =
        std::clamp(std::pow(10.0, std::clamp(targetLufs - integrated, -12.0, 12.0) / 20.0), 0.1, 4.0);

    const double srcDurationSec = double(s1 - s0) / double(sampleRate);
    const double speedScale = std::max(0.25, double(audioSpeed) / 100.0);
    const int clipFrames = std::max(1, int(std::lround((srcDurationSec / speedScale) * rate.fps())));
    constexpr Sample blockSamples = sampleRate / 2; // 0.5 s blocks
    const Source sound(pcm);
    struct Block {
        int frame;
        double db;
        bool active;
    };
    std::vector<Block> blocks;
    std::vector<double> activeDb;
    for (Sample pos = s0; pos < s1; pos += blockSamples) {
        const Sample bEnd = std::min(s1, pos + blockSamples);
        if (bEnd - pos < sampleRate / 8)
            break;
        const double db = windowRmsDb(sound, pos, bEnd);
        const bool active = db > -50.0 && db > integrated - 24.0;
        const Sample mid = pos + (bEnd - pos) / 2;
        const int frame =
            std::clamp(int(std::lround(double(mid - s0) / double(s1 - s0) * (clipFrames - 1))), 0,
                       clipFrames - 1);
        blocks.push_back({frame, db, active});
        if (active)
            activeDb.push_back(db);
    }
    if (activeDb.size() < 2)
        return {};
    const auto [minIt, maxIt] = std::ranges::minmax_element(activeDb);
    if (*maxIt - *minIt <= 2.5)
        return {};

    std::ranges::sort(activeDb);
    const double refDb = activeDb[std::min(activeDb.size() - 1, activeDb.size() * 3 / 4)];
    const double maxKeyForGain = std::min(3.5, 4.0 / std::max(0.25, clipGainOut));

    // Recompute clip gain slightly conservatively when riding so boost headroom stays open.
    if (clipGainOut > 2.2)
        clipGainOut = 2.2;
    const double keyCap = std::min(3.5, 4.0 / std::max(0.25, clipGainOut));
    (void)maxKeyForGain;

    std::vector<VolumeKey> raw;
    double lastGain = 1.0;
    for (const auto& b : blocks) {
        const double g = b.active ? std::clamp(std::pow(10.0, (refDb - b.db) * 0.85 / 20.0), 0.25, keyCap)
                                  : lastGain;
        lastGain = g;
        raw.push_back({b.frame, std::round(g * 100.0) / 100.0});
    }
    if (raw.empty())
        return {};

    // Simplify into sparse editable keyframes preserving significant changes.
    std::vector<VolumeKey> sparse;
    sparse.push_back(raw.front());
    const int minSpacing = std::max(1, int(std::lround(rate.fps() * 0.5)));
    for (size_t i = 1; i + 1 < raw.size(); ++i) {
        const bool isLast = false;
        (void)isLast;
        if (raw[i].frame - sparse.back().frame >= minSpacing &&
            std::abs(raw[i].gain - sparse.back().gain) >= 0.12)
            sparse.push_back(raw[i]);
    }
    if (raw.size() > 1 && raw.back().frame != sparse.back().frame)
        sparse.push_back(raw.back());
    return sparse.size() >= 2 ? sparse : std::vector<VolumeKey>{};
}

bool normalizeAudioFile(const QString& inputPath, const QString& outputPath, bool audioOnly,
                        const Work& work, double targetLufs) {
    QTemporaryDir scratch;
    if (!scratch.isValid())
        return false;
    const QString rawPcm = scratch.filePath("decoded.pcm");
    if (!runSoundFfmpeg({"-i", inputPath, "-vn", "-ar", QString::number(sampleRate), "-ac", "2",
                         "-f", "s16le", rawPcm},
                        work))
        return false;
    QFile rawFile(rawPcm);
    if (!rawFile.open(QIODevice::ReadOnly))
        return false;
    const QByteArray pcm = rawFile.readAll();
    rawFile.close();
    if (pcm.size() < 480 * 4 || integratedLoudness(pcm, 0, pcm.size() / 4) < -58.0)
        return false;
    const QByteArray leveled = levelAudioPcm(pcm, targetLufs);
    const QString wavPath = scratch.filePath("leveled.wav");
    writeWavFile(wavPath, leveled);
    const QString suffix = QFileInfo(outputPath).suffix().toLower();
    if (audioOnly) {
        if (suffix == "wav") {
            QFile::remove(outputPath);
            return QFile::copy(wavPath, outputPath);
        }
        const QString codec = suffix == "mp3" ? QStringLiteral("libmp3lame") : QStringLiteral("aac");
        return runSoundFfmpeg(
            {"-i", wavPath, "-vn", "-c:a", codec, "-b:a", "192k", "-ar", QString::number(sampleRate),
             "-ac", "2", outputPath},
            work);
    }
    QStringList args{"-i", inputPath, "-i", wavPath, "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy",
                     "-c:a", "aac", "-b:a", "192k", "-ar", QString::number(sampleRate), "-ac", "2",
                     "-shortest"};
    if (suffix == "mp4" || suffix == "mov")
        args << "-movflags" << "+faststart";
    args << outputPath;
    return runSoundFfmpeg(args, work);
}
std::vector<float> soundLevels(const QByteArray& pcm) {
    const Source sound(pcm);
    const Sample samples = pcm.size() / 4;
    std::vector<float> levels;
    levels.reserve(size_t(samples / reading + 1));
    for (Sample start = 0; start < samples; start += reading) {
        const auto end = std::min(samples, start + reading);
        double sum = 0;
        for (auto i = start; i < end; ++i)
            for (int c = 0; c < 2; ++c)
                sum += double(sound.at(i, c)) * sound.at(i, c);
        levels.push_back(float(std::sqrt(sum / double(2 * (end - start))) / 32768));
    }
    return levels;
}

std::vector<float> presence(const std::vector<float>& levels) {
    constexpr float audible = .008f;
    constexpr int ahead = 12, hold = 35; // Readings before and after each audible moment.
    constexpr float attack = 1.f / ahead, release = 1.f / 45;
    std::vector<float> curve(levels.size());
    int until = -1;
    float value = 0;
    for (int i = 0; i < int(levels.size()); ++i) {
        const int coming = i + ahead;
        if (coming < int(levels.size()) && levels[size_t(coming)] > audible)
            until = coming + hold;
        else if (levels[size_t(i)] > audible)
            until = std::max(until, i + hold);
        value = i <= until ? std::min(1.f, value + attack) : std::max(0.f, value - release);
        curve[size_t(i)] = value;
    }
    return curve;
}
} // namespace aureon::media

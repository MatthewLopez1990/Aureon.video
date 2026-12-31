#include "Music.hpp"
#include "Codec.hpp"
#include "MusicEar.hpp"
#include "Spectrum.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <numeric>
#include <random>
#include <span>

namespace aureon::media {
namespace {
using Channel = std::vector<float>;
using Sound = std::array<Channel, 2>;
constexpr float tau = 2 * std::numbers::pi_v<float>;

Sound unpacked(const QByteArray& pcm, Sample first, Sample end) {
    Sound sound{Channel(size_t(end - first)), Channel(size_t(end - first))};
    const Sample size = pcm.size() / 4;
    for (Sample i = std::max<Sample>(0, first); i < std::min(end, size); ++i)
        for (size_t c = 0; c < 2; ++c)
            sound[c][size_t(i - first)] = qFromLittleEndian<qint16>(pcm.constData() + i * 4 + Sample(c) * 2) / 32768.f;
    return sound;
}
double powerOf(const QByteArray& pcm) {
    double power = 0;
    for (qsizetype i = 0; i < pcm.size(); i += 2)
        power += std::pow(qFromLittleEndian<qint16>(pcm.constData() + i) / 32768., 2);
    return power / std::max<double>(1, double(pcm.size() / 2));
}
// Overlapping spectra of one channel in Hann windows, and the way back.
class Reel {
  public:
    Reel(int size, int stride) : size(size), stride(stride), roots(size_t(size / 2)), taper(size_t(size)), work(size_t(size)) {
        setRoots(roots);
        for (int i = 0; i < size; ++i)
            taper[size_t(i)] = .5f - .5f * std::cos(tau * float(i) / float(size));
    }
    int frames(size_t length) const { return 1 + int(length) / stride; }
    // The frame around sample frame * stride. `sound(i)` gives any sample, also outside the recording.
    template <class Read> std::span<const Complex> read(int frame, Read sound) {
        for (int i = 0; i < size; ++i)
            work[size_t(i)] = taper[size_t(i)] * sound(Sample(frame) * stride + i - size / 2);
        fourier(work, roots, false);
        return {work.data(), size_t(size / 2 + 1)};
    }
    // Adds a frame back. Only its first half is given.
    void write(int frame, std::span<const Complex> half, Channel& sum) {
        std::ranges::copy(half, work.begin());
        for (int k = 1; k < size / 2; ++k)
            work[size_t(size - k)] = std::conj(work[size_t(k)]);
        fourier(work, roots, true);
        // Four overlapping squared Hann windows add up to one and a half.
        const float scale = 1 / (float(size) * 1.5f);
        for (int i = 0; i < size; ++i)
            if (const auto at = Sample(frame) * stride + i - size / 2; at >= 0 && at < Sample(sum.size()))
                sum[size_t(at)] += work[size_t(i)].real() * taper[size_t(i)] * scale;
    }

  private:
    int size, stride;
    std::vector<Complex> roots;
    Channel taper;
    std::vector<Complex> work;
};

// ---- Notes stand out from the place they are played in.
// Low notes are close together and need long windows. High ones pass quickly.
struct Band {
    double from, to; // Hz
    int window;
    double around, share; // How far to look for the place around a note, in Hz and as a part of its pitch.
};
constexpr std::array bands{Band{0, 220, 16384, 12, .05}, Band{220, 1200, 8192, 45, .06}, Band{1200, sampleRate / 2., 4096, 200, .12}};
constexpr double quarter = .25;
constexpr float note = 2.5, clear = 6; // A note stands out from its place, or does so beyond doubt.

double smooth(double x) {
    x = std::clamp(x, 0., 1.);
    return x * x * (3 - 2 * x);
}
// How much of a pitch belongs to this band. Neighbouring bands cross over within an eighth.
double shareOf(const Band& band, double hz) {
    const auto across = [&](double edge) { return std::pow(std::sin(std::clamp((std::log(std::max(hz, 1e-3) / edge) / std::log(1.12) + 1) / 2, 0., 1.) * std::numbers::pi / 2), 2); };
    return (band.from > 0 ? across(band.from) : 1) * (band.to < sampleRate / 2. ? 1 - across(band.to) : 1);
}
// Values through time for a run of bins.
struct Sheet {
    int first = 0, bins = 0, frames = 0;
    std::vector<float> values;
    Sheet(int first, int bins, int frames) : first(first), bins(bins), frames(frames), values(size_t(bins) * size_t(frames)) {}
    float* row(int frame) { return values.data() + size_t(frame) * size_t(bins); }
    const float* row(int frame) const { return values.data() + size_t(frame) * size_t(bins); }
};
// How loud the place is under the notes: a low quarter of what is around each pitch. Measured at points half a
// neighbourhood apart and joined up in between.
Sheet placeUnder(const Sheet& power, const Band& band) {
    struct Point {
        double at, reach;
    };
    std::vector<Point> points;
    for (double k = power.first; k < power.first + power.bins; k += points.back().reach / 2)
        points.push_back({k, std::max({band.around * band.window / sampleRate, k * band.share, 3.})});
    points.push_back({double(power.first + power.bins - 1), points.back().reach});
    const size_t count = points.size();
    std::vector<float> level(count * size_t(power.frames)), near;
    const float bias = float(-std::log(1 - quarter)); // Where that quarter lies in steady noise.
    for (int t = 0; t < power.frames; ++t)
        for (size_t p = 0; p < count; ++p) {
            const int from = std::max(0, int(points[p].at - points[p].reach) - power.first);
            const int to = std::min(power.bins, int(points[p].at + points[p].reach) + 1 - power.first);
            near.assign(power.row(t) + from, power.row(t) + to);
            const auto low = near.begin() + std::ptrdiff_t(double(near.size() - 1) * quarter);
            std::nth_element(near.begin(), low, near.end());
            level[size_t(t) * count + p] = std::log(*low / bias + 1e-20f);
        }
    Sheet place(power.first, power.bins, power.frames);
    std::vector<float> steady(count);
    for (int t = 0; t < power.frames; ++t) {
        for (size_t p = 0; p < count; ++p) {
            float sum = 0;
            for (int d = -2; d <= 2; ++d)
                sum += level[size_t(std::clamp(t + d, 0, power.frames - 1)) * count + p];
            steady[p] = sum / 5;
        }
        size_t p = 0;
        for (int k = 0; k < power.bins; ++k) {
            while (p + 2 < count && points[p + 1].at <= power.first + k)
                ++p;
            const double step = std::max(1e-3, points[p + 1].at - points[p].at);
            const float part = float(std::clamp((power.first + k - points[p].at) / step, 0., 1.));
            place.row(t)[k] = std::exp(std::lerp(steady[p], steady[p + 1], part));
        }
    }
    return place;
}
// The mean of a run of values around each one. The ends count again beyond the edges.
std::vector<double> averaged(const std::vector<double>& values, int width) {
    std::vector<double> result(values.size());
    const int size = int(values.size()), before = width / 2, after = width - 1 - before;
    double sum = 0;
    const auto at = [&](int i) { return values[size_t(std::clamp(i, 0, size - 1))]; };
    for (int i = -before; i <= after; ++i)
        sum += at(i);
    for (int i = 0; i < size; ++i) {
        result[size_t(i)] = sum / width;
        sum += at(i + after + 1) - at(i - before);
    }
    return result;
}
struct Voicing { // One channel in one band.
    std::vector<std::vector<Complex>> spectra;
    Sheet power, place;
};
// How far a pitch stands out from the place, held over a few frames. Zero where it does not.
float standing(const Voicing& v, int t, int k) {
    const float place = v.place.row(t)[k];
    if (v.power.row(t)[k] <= place)
        return 0;
    float held = 0;
    for (int d = -2; d <= 2; ++d)
        held += v.power.row(std::clamp(t + d, 0, v.power.frames - 1))[k];
    return held / (5 * place);
}
Voicing voicingOf(const Channel& music, const Band& band, Reel& reel, int first, int bins) {
    const int frames = reel.frames(music.size());
    Voicing v{std::vector<std::vector<Complex>>(size_t(frames)), Sheet(first, bins, frames), Sheet(first, bins, 0)};
    const auto sound = [&](Sample i) { return i < 0 || i >= Sample(music.size()) ? 0.f : music[size_t(i)]; };
    for (int t = 0; t < frames; ++t) {
        const auto spectrum = reel.read(t, sound).subspan(size_t(first), size_t(bins));
        v.spectra[size_t(t)].assign(spectrum.begin(), spectrum.end());
        std::ranges::transform(spectrum, v.power.row(t), [](Complex x) { return std::norm(x); });
    }
    v.place = placeUnder(v.power, band);
    return v;
}
// What the ear took from one band.
struct Listening {
    Band band;
    int first = 0, bins = 0;
    std::vector<Voicing> voicing = {}; // One for each channel.
    int stride() const { return band.window / 4; }
    double hz(int k) const { return double(first + k) * sampleRate / band.window; }
};
Listening listened(const Sound& music, const Band& band, const Work& work) {
    Reel reel(band.window, band.window / 4);
    Listening l{band};
    while (shareOf(band, l.hz(0)) <= 0)
        ++l.first;
    l.bins = band.window / 2 + 1 - l.first;
    while (shareOf(band, l.hz(l.bins - 1)) <= 0)
        --l.bins;
    for (const auto& channel : music) {
        work.check();
        l.voicing.push_back(voicingOf(channel, band, reel, l.first, l.bins));
    }
    return l;
}
// How sure it is that a band holds music, frame by frame. The ear takes some of any place for music. Real music is
// mostly notes, so where few stand out it is the place.
std::vector<double> musicIn(const Listening& l) {
    const auto frames = size_t(l.voicing[0].power.frames);
    std::vector<double> tonal(frames, 0), whole(frames, 1e-20);
    for (const auto& v : l.voicing)
        for (int t = 0; t < v.power.frames; ++t)
            for (int k = 0; k < l.bins; ++k) {
                whole[size_t(t)] += v.power.row(t)[k];
                if (standing(v, t, k) > note)
                    tonal[size_t(t)] += v.power.row(t)[k] - v.place.row(t)[k];
            }
    const int span = std::max(1, int(1.5 * sampleRate / l.stride()));
    tonal = averaged(tonal, span);
    whole = averaged(whole, span);
    std::vector<double> sure(frames);
    for (size_t t = 0; t < frames; ++t)
        sure[t] = smooth((tonal[t] / whole[t] - .35) / .2);
    return sure;
}
// How sure it is that music plays within a few seconds of each frame, in any band. A place can cover the music in some
// bands, and its last notes in all of them. `sure` says it for each band alone.
std::vector<double> musicAround(size_t frames, int stride, const std::vector<std::vector<double>>& sure) {
    constexpr double around = 6; // Seconds.
    std::vector<double> most(frames, 0);
    for (size_t b = 0; b < sure.size(); ++b) {
        const double other = bands[b].window / 4., step = stride / other, reach = around * sampleRate / other;
        for (size_t t = 0; t < frames; ++t) {
            const auto from = sure[b].begin() + std::ptrdiff_t(std::max(0., double(t) * step - reach));
            const auto to = sure[b].begin() + std::ptrdiff_t(std::min(double(sure[b].size()), double(t) * step + reach + 1));
            most[t] = std::max(most[t], *std::max_element(from, to));
        }
    }
    return most;
}
// Adds what has to go from one band to `notes`: every note, less the sound of the place it covered. Where music plays
// around it, a note that stands out clearly goes even if the rest of its band is the place alone.
void addNotes(const Listening& l, const std::vector<double>& sure, const std::vector<double>& around, Sound& notes, std::mt19937& random, const Work& work) {
    Reel reel(l.band.window, l.stride());
    std::vector<float> weight(static_cast<size_t>(l.bins));
    for (int k = 0; k < l.bins; ++k)
        weight[size_t(k)] = float(shareOf(l.band, l.hz(k)));
    const auto even = [&] { return (float(random() >> 8) + .5f) / float(1 << 24); };
    std::vector<Complex> gone(size_t(l.band.window / 2 + 1));
    for (size_t c = 0; c < 2; ++c) {
        work.check();
        const auto& v = l.voicing[c];
        for (int t = 0; t < v.power.frames; ++t) {
            const float here = float(sure[size_t(t)]), scene = float(around[size_t(t)]);
            if (scene <= 0)
                continue;
            std::ranges::fill(gone, Complex{});
            for (int k = 0; k < l.bins; ++k)
                if (const auto out = standing(v, t, k); out > note) {
                    const auto place = std::polar(std::sqrt(-v.place.row(t)[k] * std::log(even())), tau * even());
                    gone[size_t(l.first + k)] = (v.spectra[size_t(t)][size_t(k)] - place) * ((out > clear ? scene : here) * weight[size_t(k)]);
                }
            reel.write(t, gone, notes[c]);
        }
    }
}
// All the notes in what the ear took for music.
Sound notesIn(const Sound& music, std::mt19937& random, const Work& work) {
    Sound notes{Channel(music[0].size()), Channel(music[0].size())};
    std::vector<std::vector<double>> sure, around;
    // Loud notes hide quiet ones beside them, so it listens again when those are gone.
    for (const bool again : {false, true}) {
        auto rest = music;
        for (size_t c = 0; c < 2; ++c)
            std::ranges::transform(rest[c], notes[c], rest[c].begin(), std::minus{});
        std::vector<Listening> heard;
        for (const auto& band : bands)
            heard.push_back(listened(rest, band, work));
        if (!again) {
            for (const auto& l : heard)
                sure.push_back(musicIn(l));
            for (size_t b = 0; b < bands.size(); ++b)
                around.push_back(musicAround(sure[b].size(), heard[b].stride(), sure));
        }
        for (size_t b = 0; b < bands.size(); ++b)
            addNotes(heard[b], sure[b], around[b], notes, random, work);
    }
    return notes;
}

// ---- The ear listens at 44.1 kHz.
// Sound at `up` / `down` times its rate, through a windowed sinc.
Channel resampled(const Channel& in, int up, int down, size_t length) {
    constexpr int reach = 24;
    const double cut = std::min(1., double(up) / down) * .96;
    const int half = int(std::ceil(reach / cut));
    std::vector<Channel> phases; // One filter for every place between two samples.
    for (int p = 0; p < up; ++p) {
        auto& filter = phases.emplace_back(size_t(2 * half));
        for (int i = 0; i < 2 * half; ++i) {
            const double x = i - half + 1 - double(p) / up, turn = std::numbers::pi * x * cut;
            const double sinc = std::abs(turn) < 1e-9 ? 1 : std::sin(turn) / turn;
            filter[size_t(i)] = float(cut * sinc * (.5 + .5 * std::cos(std::numbers::pi * std::clamp(x / half, -1., 1.))));
        }
    }
    Channel out(length);
    for (size_t n = 0; n < length; ++n) {
        const Sample place = Sample(n) * down, base = place / up;
        const auto& filter = phases[size_t(place % up)];
        float sum = 0;
        for (int i = std::max<Sample>(0, half - 1 - base); i < 2 * half; ++i) {
            const auto at = base + i - half + 1;
            if (at >= Sample(in.size()))
                break;
            sum += in[size_t(at)] * filter[size_t(i)];
        }
        out[n] = sum;
    }
    return out;
}
// Six seconds of music. Sound beyond both ends is mirrored, the way the model learned it.
Channel heard(MusicEar& ear, Reel& reel, std::span<const float> sound) {
    using E = MusicEar;
    constexpr Sample last = E::length - 1;
    const auto read = [&](Sample i) {
        i = i < 0 ? -i : i > last ? 2 * last - i : i;
        return i < Sample(sound.size()) ? sound[size_t(i)] : 0.f;
    };
    E::Page page(size_t(2) * E::bins * E::frames), music(page.size());
    const auto cell = [](int part, int k, int t) { return (size_t(part) * E::bins + size_t(k)) * E::frames + size_t(t); };
    for (int t = 0; t < E::frames; ++t) {
        const auto spectrum = reel.read(t, read);
        for (int k = 0; k < E::bins; ++k) {
            page[cell(0, k, t)] = spectrum[size_t(k)].real();
            page[cell(1, k, t)] = spectrum[size_t(k)].imag();
        }
    }
    ear.hear(page, music);
    Channel out(static_cast<size_t>(E::length));
    std::vector<Complex> half(static_cast<size_t>(E::bins));
    for (int t = 0; t < E::frames; ++t) {
        for (int k = 0; k < E::bins; ++k)
            half[size_t(k)] = {music[cell(0, k, t)], music[cell(1, k, t)]};
        reel.write(t, half, out);
    }
    return out;
}
} // namespace

bool canLiftMusic() {
    return musicEarInstalled();
}
QByteArray liftMusic(const QByteArray& pcm, const Work& work) {
    using E = MusicEar;
    work.check();
    ensure(canLiftMusic(), "Telling music from other sound needs Aureon on a Mac.");
    ensure(pcm.size() % 4 == 0, "Choose a clip with stereo sound.");
    const Sample count = pcm.size() / 4;
    if (!count)
        return {};
    constexpr Sample hop = E::length * 3 / 4, ease = E::length - hop;
    const Sample length = (count * 147 + 159) / 160;
    const auto ear = openMusicEar();
    Reel reel(E::window, E::stride);
    const auto sound = unpacked(pcm, 0, count);
    const bool twice = sound[0] != sound[1];
    const Sample pieces = length <= E::length ? 1 : 1 + (length - E::length + hop - 1) / hop;
    QByteArray result(pcm.size(), Qt::Uninitialized);
    Sample done = 0;
    for (size_t c = 0; c < (twice ? 2 : 1); ++c) {
        const auto in = resampled(sound[c], 147, 160, size_t(length));
        Channel sum(static_cast<size_t>(length));
        for (Sample piece = 0; piece < pieces; ++piece) {
            work.check();
            const Sample from = piece * hop, size = std::min<Sample>(E::length, length - from);
            const std::span part(in.data() + from, size_t(size));
            if (std::ranges::any_of(part, [](float x) { return x != 0; })) {
                const auto music = heard(*ear, reel, part);
                for (Sample i = 0; i < size; ++i) {
                    // One piece fades into the next where they overlap.
                    const float in = piece ? std::min(1.f, (float(i) + .5f) / float(ease)) : 1;
                    const float out = piece + 1 < pieces ? std::min(1.f, (float(E::length - i) - .5f) / float(ease)) : 1;
                    sum[size_t(from + i)] += music[size_t(i)] * std::min(in, out);
                }
            }
            if (work.progress)
                work.progress(int(100 * ++done / (pieces * (twice ? 2 : 1))));
        }
        const auto out = resampled(sum, 160, 147, size_t(count));
        for (Sample i = 0; i < count; ++i)
            for (size_t to = c; to < (twice ? c + 1 : 2); ++to)
                qToLittleEndian(qint16(std::clamp(std::lround(out[size_t(i)] * 32768), -32768L, 32767L)), result.data() + i * 4 + Sample(to) * 2);
    }
    return result;
}

QByteArray withoutMusic(const QByteArray& pcm, const QByteArray& music, const Work& work) {
    constexpr double quietest = 1e-5, least = .01; // Music under -50 dB, or 20 dB under everything else, is not heard.
    constexpr Sample piece = 40 * sampleRate, margin = 2 * sampleRate, ease = sampleRate / 10;
    work.check();
    ensure(pcm.size() == music.size() && pcm.size() % 4 == 0, "The music found belongs to another recording.");
    const Sample count = pcm.size() / 4;
    std::mt19937 random(1);
    Sound gone{Channel(static_cast<size_t>(count)), Channel(static_cast<size_t>(count))};
    // Long recordings go in pieces, each with a little of what is around it.
    for (Sample first = 0; first < count; first += piece) {
        const Sample from = first - margin, end = std::min(count, first + piece + ease) + margin;
        const auto notes = notesIn(unpacked(music, from, end), random, work);
        for (Sample i = first; i < std::min(count, first + piece + ease); ++i) {
            const float in = first ? std::min(1.f, float(i - first) / float(ease)) : 1;
            const float out = first + piece < count ? std::clamp(float(first + piece + ease - i) / float(ease), 0.f, 1.f) : 1;
            for (size_t c = 0; c < 2; ++c)
                gone[c][size_t(i)] += notes[c][size_t(i - from)] * std::min(in, out);
        }
    }
    double power = 0;
    for (const auto& channel : gone)
        for (const float x : channel)
            power += double(x) * x;
    power /= std::max<double>(1, double(2 * count));
    if (power < quietest || power < least * powerOf(pcm))
        return pcm;
    QByteArray place(pcm.size(), Qt::Uninitialized);
    for (Sample i = 0; i < count; ++i)
        for (size_t c = 0; c < 2; ++c) {
            const auto at = i * 4 + Sample(c) * 2;
            const long left = std::lround(qFromLittleEndian<qint16>(pcm.constData() + at) - gone[c][size_t(i)] * 32768);
            qToLittleEndian(qint16(std::clamp(left, -32768L, 32767L)), place.data() + at);
        }
    return place;
}
#ifndef Q_OS_MACOS
bool musicEarInstalled() {
    return false;
}
std::unique_ptr<MusicEar> openMusicEar() {
    return {};
}
#endif
Stems splitMusic(const QByteArray& pcm, const Work& work) {
    if (!canLiftMusic() || pcm.isEmpty())
        return splitSound(pcm, work);
    Stems stems{withoutMusic(pcm, liftMusic(pcm, work), {work.cancelled, {}}), QByteArray(pcm.size(), Qt::Uninitialized)};
    for (qsizetype i = 0; i < pcm.size(); i += 2) {
        const int whole = qFromLittleEndian<qint16>(pcm.constData() + i), place = qFromLittleEndian<qint16>(stems.effects.constData() + i);
        const int music = std::clamp(whole - place, -32768, 32767);
        qToLittleEndian(qint16(music), stems.music.data() + i);
        qToLittleEndian(qint16(whole - music), stems.effects.data() + i);
    }
    return stems;
}
} // namespace aureon::media

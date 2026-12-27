#include "Rhythm.hpp"
#include "Codec.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace aureon::media {
namespace {
constexpr int hop = sampleRate / 200; // Loudness is followed every 5 ms.
constexpr double hopsPerSecond = double(sampleRate) / hop;
constexpr Sample context = 8 * sampleRate;
constexpr double quietest = 1e-7;            // -70 dBFS. Anything softer counts as silence.
constexpr int lookBack = 10, apart = 8;      // Hops a hit must rise above, and stay clear of.
constexpr double faintHit = 4, clearHit = 9; // Decibels gained, summed over the bands.
constexpr double accentShare = .6;           // Of the usual strong hit nearby.
constexpr double slowest = 48, fastest = 210, periodStep = .004;
constexpr int windowSeconds = 12, windowStep = 2;
constexpr int phases = 48;
constexpr int fewestBeats = 6, longestGap = 8;
// Clarity that proves a steady beat, and what is enough beside a proven stretch.
constexpr double steady = .5, carried = .35;

struct Hit {
    Sample at;
    double rise, weight = 0;
};
struct Beat {
    Sample at;
    bool heard;
    double clarity;
    int run = 0;
};
using Bands = std::array<float, 3>;
using Hits = std::vector<Hit>;

// Reports forward progress and stops as soon as the work is cancelled.
class Steps {
  public:
    explicit Steps(const Work& work) : work(work) { work.check(); }
    void reach(int percent) {
        if (percent > last && work.progress)
            work.progress(percent);
        last = std::max(last, percent);
        work.check();
    }

  private:
    const Work& work;
    int last = -1;
};

// A state variable filter that separates the sound below and above one frequency.
struct Split {
    explicit Split(double hz)
        : g(std::tan(std::numbers::pi * hz / sampleRate)), a(1 / (1 + g * (g + damping))) {}
    void hear(double in) {
        const double v3 = in - s2, v1 = a * s1 + g * a * v3, v2 = s2 + g * v1;
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        low = v2;
        high = in - damping * v1 - v2;
    }
    static constexpr double damping = std::numbers::sqrt2;
    double g, a, s1 = 0, s2 = 0, low = 0, high = 0;
};

// The energy of bass, middle and treble in each hop. Channels are never summed, so none cancel.
std::vector<Bands> energies(std::span<const qint16> pcm, Steps& steps) {
    std::vector<Bands> result(pcm.size() / 2 / hop + 1);
    std::array<Split, 2> bass{Split(180), Split(180)}, treble{Split(2500), Split(2500)};
    for (size_t h = 0; h < result.size(); ++h) {
        std::array<double, 3> sum{};
        const size_t end = std::min(pcm.size(), (h + 1) * hop * 2);
        for (size_t i = h * hop * 2; i < end; ++i) {
            const double in = pcm[i] / 32768. + 1e-12; // The offset keeps silent filters fast.
            auto &low = bass[i % 2], &high = treble[i % 2];
            low.hear(in);
            high.hear(in);
            const double middle = in - low.low - high.high;
            sum[0] += low.low * low.low;
            sum[1] += middle * middle;
            sum[2] += high.high * high.high;
        }
        for (int b = 0; b < 3; ++b)
            result[h][b] = float(sum[b] / (hop * 2));
        if (h % 512 == 0)
            steps.reach(int(h * 70 / result.size()));
    }
    return result;
}

// Decibels each hop gains over the moments just before it. Sound far below its surroundings
// gains little, so a quiet passage keeps its own hits without small ones rivaling loud ones.
std::vector<float> rises(const std::vector<Bands>& energy, bool fromSilence) {
    const int size = int(energy.size()), around = int(context / hop);
    std::vector<float> result(size);
    std::vector<double> total(size + 1), level(size);
    for (int b = 0; b < 3; ++b) {
        for (int h = 0; h < size; ++h)
            total[h + 1] = total[h] + energy[h][b];
        const double faintest = std::max(quietest, total[size] / size * 1e-4);
        const auto floorAt = [&](int h) {
            const int first = std::max(0, h - around), end = std::min(size, h + around);
            return std::max(faintest, (total[end] - total[first]) / (end - first) * 1e-2);
        };
        for (int h = 0; h < size; ++h)
            level[h] = 10 * std::log10(energy[h][b] + floorAt(h));
        for (int h = fromSilence ? 0 : lookBack; h < size; ++h) {
            double before = h < 2 ? 10 * std::log10(floorAt(h)) : -1e9;
            for (int i = std::max(0, h - lookBack); i <= h - 2; ++i)
                before = std::max(before, level[i]);
            result[h] += float(std::clamp(level[h] - before, 0., 30.));
        }
    }
    return result;
}

// The attack inside a few hops, to the nearest millisecond.
Sample attack(std::span<const qint16> pcm, Sample first, Sample last) {
    constexpr int piece = sampleRate / 1000, prior = 10;
    const Sample size = Sample(pcm.size() / 2);
    const auto loudness = [&](Sample at) {
        double sum = 0;
        for (Sample i = std::max<Sample>(0, at) * 2; i < std::min(size, at + piece) * 2; ++i)
            sum += double(pcm[i]) * pcm[i];
        return sum;
    };
    const Sample from = first - hop;
    double before = 0, peak = 0;
    for (int i = 1; i <= prior; ++i)
        before += loudness(from - i * piece) / prior;
    for (Sample at = from; at < last + hop; at += piece)
        peak = std::max(peak, loudness(at));
    if (peak < before * 4)
        return first; // Too little contrast in the full mix to place it more closely.
    for (Sample at = from; at < last + hop; at += piece)
        if (loudness(at) >= before + (peak - before) * .2)
            return std::max<Sample>(0, at);
    return first;
}

// Weighs each hit against the strong hits within four seconds of it.
void weigh(Hits& hits) {
    double sum = 0, squares = 0;
    size_t first = 0, end = 0;
    for (auto& hit : hits) {
        for (; end < hits.size() && hits[end].at <= hit.at + 4 * sampleRate; ++end) {
            sum += hits[end].rise;
            squares += hits[end].rise * hits[end].rise;
        }
        for (; hits[first].at < hit.at - 4 * sampleRate; ++first) {
            sum -= hits[first].rise;
            squares -= hits[first].rise * hits[first].rise;
        }
        hit.weight = std::min(1.25, hit.rise * sum / squares);
    }
}

Hits findHits(std::span<const qint16> pcm, const std::vector<float>& rise) {
    Hits hits;
    const int size = int(rise.size());
    for (int h = 0; h < size; ++h) {
        if (rise[h] < faintHit)
            continue;
        const auto earlier = std::span(rise).subspan(std::max(0, h - apart), std::min(h, apart));
        const auto later = std::span(rise).subspan(h, std::min(apart + 1, size - h));
        if ((!earlier.empty() && std::ranges::max(earlier) >= rise[h]) ||
            std::ranges::max(later) > rise[h])
            continue;
        int start = h;
        while (start > 0 && h - start < 4 && rise[start - 1] >= rise[h] / 2)
            --start;
        hits.push_back({attack(pcm, Sample(start) * hop, Sample(h) * hop), rise[h]});
    }
    weigh(hits);
    return hits;
}

std::vector<Sample> findAccents(const Hits& hits) {
    std::vector<Sample> result;
    const auto stronger = [&](const Hit& other, const Hit& hit) {
        return std::abs(other.at - hit.at) < sampleRate / 10 &&
               (other.rise > hit.rise || (other.rise == hit.rise && other.at < hit.at));
    };
    for (size_t i = 0; i < hits.size(); ++i) {
        const auto near = std::span(hits).subspan(i < 3 ? 0 : i - 3);
        if (hits[i].rise >= clearHit && hits[i].weight >= accentShare &&
            std::ranges::none_of(near.first(std::min<size_t>(7, near.size())),
                                 [&](const Hit& other) { return stronger(other, hits[i]); }))
            result.push_back(hits[i].at);
    }
    return result;
}

// One candidate beat length, with the tolerance for playing around it.
struct Tempo {
    explicit Tempo(double seconds) : period(seconds) {
        const double sigma = (.02 + .02 * seconds) / seconds;
        area = sigma * std::sqrt(2 * std::numbers::pi);
        for (int i = 0; i < phases; ++i) {
            const double away = std::min(i, phases - i) / double(phases) / sigma;
            near[i] = float(std::exp(-away * away / 2));
        }
        // Fast tempos are often a slower beat with busy notes between, so they need more proof.
        const double octaves = std::log2(60 / seconds / 120) / (seconds < .5 ? .9 : 1.4);
        usual = std::exp(-octaves * octaves / 2);
    }
    double period, area, usual;
    std::array<float, phases> near;
};
std::vector<Tempo> tempos() {
    std::vector<Tempo> result;
    for (double period = 60 / fastest; period <= 60 / slowest; period *= 1 + periodStep)
        result.emplace_back(period);
    return result;
}

// How well one tempo explains some hits, using the share of them that lands on its beats and the
// share of its beats that have a hit. Fit compares tempos. Clarity, also from 0 to 1, discounts
// what chance would place on the beats, so it tells music from uneven sound.
struct Match {
    float fit = 0, clarity = 0;
};
Match match(std::span<const Hit> hits, const Tempo& tempo) {
    const double span = double(hits.back().at - hits.front().at) / sampleRate;
    const double beats = span / tempo.period + 1;
    if (beats < fewestBeats - .5)
        return {};
    std::array<float, phases * 2> strong{}, squares{};
    double total = 0, totalSquares = 0;
    for (const auto& hit : hits) {
        const double turns = double(hit.at - hits.front().at) / sampleRate / tempo.period;
        const int phase = int((turns - std::floor(turns)) * phases) % phases;
        const double q = hit.weight * hit.weight;
        strong[phase] += float(q);
        squares[phase] += float(q * q);
        total += q;
        totalSquares += q * q;
    }
    std::copy_n(strong.begin(), phases, strong.begin() + phases);
    std::copy_n(squares.begin(), phases, squares.begin() + phases);
    const double count = total * total / totalSquares;
    const double chance =
        std::min(.9, tempo.area + 2.5 * std::sqrt(tempo.area * (1 - tempo.area) / count));
    Match best;
    for (int phase = 0; phase < phases; ++phase) {
        float on = 0, onSquares = 0;
        for (int i = 0; i < phases; ++i) {
            on += tempo.near[i] * strong[phase + i];
            onSquares += tempo.near[i] * squares[phase + i];
        }
        if (on <= 0)
            continue;
        const double covered = std::min(1., double(on) * on / onSquares / beats);
        best.fit = std::max(best.fit, float(on / total * covered));
        if (const double share = (on / total - chance) / (1 - chance); share > 0)
            best.clarity = std::max(best.clarity, float(2 * share * covered / (share + covered)));
    }
    return best;
}

// The tempo and its clarity in overlapping windows.
struct Moment {
    Sample first, end;
    int tempo = 0;
    double clarity = 0;
};
std::vector<Moment> followTempo(const Hits& hits, const std::vector<Tempo>& tempos, Sample length,
                                Steps& steps) {
    std::vector<Moment> moments;
    for (Sample at = 0; at == 0 || at + (windowSeconds - windowStep) * sampleRate < length;
         at += windowStep * sampleRate)
        moments.push_back({at, std::min(length, at + windowSeconds * sampleRate)});
    const int count = int(tempos.size());
    std::vector<std::vector<float>> clear(moments.size(), std::vector<float>(count));
    std::vector<std::vector<int>> from(moments.size(), std::vector<int>(count));
    std::vector<double> score(count), next(count);
    for (size_t m = 0; m < moments.size(); ++m) {
        const auto first = std::ranges::lower_bound(hits, moments[m].first, {}, &Hit::at);
        const auto end = std::ranges::lower_bound(hits, moments[m].end, {}, &Hit::at);
        const std::span<const Hit> heard(first, end);
        const int best = int(std::ranges::max_element(score) - score.begin());
        for (int t = 0; t < count; ++t) {
            Match heardAs;
            if (std::ssize(heard) >= fewestBeats)
                heardAs = match(heard, tempos[t]);
            clear[m][t] = heardAs.clarity;
            // A new tempo must be clearly better than the one before it.
            const double kept = std::max(score[t], score[best] - .25);
            from[m][t] = kept > score[t] ? best : t;
            next[t] = kept + heardAs.fit * tempos[t].usual;
        }
        std::swap(score, next);
        steps.reach(70 + int((m + 1) * 20 / moments.size()));
    }
    int tempo = int(std::ranges::max_element(score) - score.begin());
    for (int m = int(moments.size()) - 1; m >= 0; --m) {
        moments[m].tempo = tempo;
        moments[m].clarity = clear[m][tempo];
        tempo = from[m][tempo];
    }
    return moments;
}

const Hit* hitNear(const Hits& hits, Sample at, Sample within) {
    const Hit* best = nullptr;
    for (auto i = std::ranges::lower_bound(hits, at - within, {}, &Hit::at);
         i != hits.end() && i->at <= at + within; ++i)
        if (!best || std::abs(i->at - at) < std::abs(best->at - at))
            best = &*i;
    return best;
}

// The chain of evenly spaced moments that meets the most hits.
std::vector<Beat> chain(const Hits& hits, const std::vector<Tempo>& tempos,
                        const std::vector<Moment>& moments, int hops, Steps& steps) {
    std::vector<float> reward(hops);
    for (const auto& hit : hits)
        for (int i = -4; i <= 4; ++i)
            if (const auto h = hit.at / hop + i; h >= 0 && h < hops)
                reward[h] = std::max(reward[h], float(hit.weight * std::exp(-i * i / 8.)));
    const auto periodAt = [&](int h) {
        const double middle = h / hopsPerSecond - windowSeconds / 2.;
        const auto m = std::clamp<Sample>(std::lround(middle / windowStep), 0, std::ssize(moments) - 1);
        return tempos[moments[m].tempo].period * hopsPerSecond;
    };
    std::vector<float> score(hops), cost;
    std::vector<int> from(hops, -1);
    double period = 0;
    int shortest = 0;
    for (int h = 0; h < hops; ++h) {
        if (const double now = periodAt(h); now != period) {
            period = now;
            shortest = int(period * .7);
            cost.resize(int(period * 1.4) - shortest);
            for (int i = 0; i < std::ssize(cost); ++i)
                cost[i] = float(120 * std::pow(std::log((shortest + i) / period), 2));
        }
        float best = 0;
        for (int i = 0; i < std::ssize(cost) && h - shortest - i >= 0; ++i)
            if (const float value = score[h - shortest - i] - cost[i]; value > best) {
                best = value;
                from[h] = h - shortest - i;
            }
        score[h] = best + reward[h];
        if (h % 4096 == 0)
            steps.reach(90 + int(Sample(h) * 9 / hops));
    }
    const auto tail = score.end() - std::min(hops, int(period * 1.4));
    std::vector<Beat> beats;
    for (int h = int(std::max_element(tail, score.end()) - score.begin()); h >= 0; h = from[h]) {
        const Sample at = Sample(h) * hop + hop / 2;
        const auto within = Sample(periodAt(h) * hop * .06);
        const auto* hit = hitNear(hits, at, std::max<Sample>(within, sampleRate / 40));
        double clear = 0;
        for (const auto& moment : moments)
            if (moment.first <= at && at < moment.end)
                clear = std::max(clear, moment.clarity);
        beats.push_back({hit ? hit->at : at, bool(hit), clear});
    }
    std::ranges::reverse(beats);
    return beats;
}

// Drops beats that only guess before, after or between the music.
std::vector<Beat> believable(const std::vector<Beat>& beats) {
    std::vector<Beat> result;
    int run = 0;
    const auto keep = [&](std::span<const Beat> part) {
        const auto starts = [](auto first, auto end) {
            return first->heard && std::count_if(first, std::min(first + 4, end),
                                                 [](const Beat& b) { return b.heard; }) >= 3;
        };
        while (!part.empty() && !starts(part.begin(), part.end()))
            part = part.subspan(1);
        while (!part.empty() && !starts(part.rbegin(), part.rend()))
            part = part.first(part.size() - 1);
        if (std::ranges::count_if(part, &Beat::heard) < fewestBeats ||
            std::ranges::max(part, {}, &Beat::clarity).clarity < steady)
            return;
        ++run;
        for (auto beat : part) {
            beat.run = run;
            result.push_back(beat);
        }
    };
    size_t first = 0;
    int missed = 0;
    for (size_t i = 0; i < beats.size(); ++i) {
        missed = beats[i].heard ? 0 : missed + 1;
        if (beats[i].clarity >= carried && missed <= longestGap)
            continue;
        keep(std::span(beats).subspan(first, i - first));
        first = i + 1;
    }
    keep(std::span(beats).subspan(first));
    return result;
}

double usualBpm(std::vector<double> lengths) {
    const auto middle = lengths.begin() + std::ssize(lengths) / 2;
    std::ranges::nth_element(lengths, middle);
    const double median = *middle;
    double sum = 0;
    int count = 0;
    for (const auto length : lengths)
        if (std::abs(length - median) < median * .08) {
            sum += length;
            ++count;
        }
    return 60 * count / sum;
}

int frameNearest(Rate rate, Sample at) {
    const int frame = rate.frameAt(at);
    return frame < maxFrames && rate.sampleAt(frame + 1) - at < at - rate.sampleAt(frame) ? frame + 1
                                                                                          : frame;
}
} // namespace

Rhythm analyzeRhythm(const QByteArray& pcm, Rate rate, int startFrame, int endFrame, const Work& work) {
    Steps steps(work);
    ensure(pcm.size() % 4 == 0, "The soundtrack is incomplete.");
    const Sample size = pcm.size() / 4;
    ensure(startFrame >= 0 && startFrame <= endFrame && endFrame <= maxFrames &&
               rate.sampleAt(endFrame) <= size,
           "Choose a range inside the soundtrack.");
    Rhythm result;
    if (startFrame == endFrame)
        return result;
    const Sample first = std::max<Sample>(0, rate.sampleAt(startFrame) - context);
    const Sample end = std::min(size, rate.sampleAt(endFrame) + context);
    const std::span sound(reinterpret_cast<const qint16*>(pcm.constData()) + first * 2,
                          size_t(end - first) * 2);
    const auto rise = rises(energies(sound, steps), first == 0);
    const auto hits = findHits(sound, rise);
    const auto add = [&](std::vector<int>& frames, Sample at) {
        const int frame = frameNearest(rate, first + at);
        if (frame < startFrame || frame >= endFrame)
            return false;
        if (frames.empty() || frames.back() < frame)
            frames.push_back(frame);
        return true;
    };
    for (const auto at : findAccents(hits))
        add(result.accents, at);

    const auto choices = tempos();
    const auto moments = followTempo(hits, choices, end - first, steps);
    const auto beats = believable(chain(hits, choices, moments, int(rise.size()), steps));
    std::vector<double> lengths;
    double clear = 0;
    int count = 0;
    for (size_t i = 0; i < beats.size(); ++i) {
        if (!add(result.beats, beats[i].at))
            continue;
        clear += beats[i].clarity;
        ++count;
        const auto other = i > 0 && beats[i - 1].run == beats[i].run ? i - 1 : i + 1;
        lengths.push_back(std::abs(double(beats[i].at - beats[other].at)) / sampleRate);
    }
    if (count) {
        result.bpm = usualBpm(std::move(lengths));
        result.confidence = std::min(1., clear / count);
    }
    steps.reach(100);
    return result;
}
} // namespace aureon::media

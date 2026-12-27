#include "Seam.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace aureon::media {
namespace {
constexpr int memory = 12;     // Earlier frames a replay is compared with.
constexpr int reach = 24;      // How far into a continuation a replay may last.
constexpr double still = .35;  // Mean levels per channel. Less than this is not motion.

constexpr double redrawn = 8;  // A larger lasting change is another shot, not redrawn detail.

double difference(const StripFrame& a, const StripFrame& b) {
    const auto size = std::min(a.size(), b.size());
    qint64 total = 0;
    for (qsizetype i = 0; i < size; ++i)
        total += std::abs(int(uchar(a[i])) - int(uchar(b[i])));
    return size ? double(total) / double(size) : 0;
}
double median(std::vector<double> values) {
    if (values.empty())
        return 0;
    const auto middle = values.begin() + std::ssize(values) / 2;
    std::ranges::nth_element(values, middle);
    return *middle;
}
double usualStep(const Strip& frames, int first, int end) {
    std::vector<double> steps;
    for (int i = std::max(1, first + 1); i < end; ++i)
        steps.push_back(difference(frames[i - 1], frames[i]));
    return median(std::move(steps));
}

struct Levels {
    double mean = 0, spread = 0;
};
Levels levels(const Strip& frames, int first, int end, int channel) {
    double sum = 0, squares = 0;
    qint64 count = 0;
    for (int i = first; i < end; ++i)
        for (qsizetype at = channel; at < frames[i].size(); at += 3, ++count) {
            const double value = uchar(frames[i][at]);
            sum += value;
            squares += value * value;
        }
    if (!count)
        return {};
    const double mean = sum / double(count);
    return {mean, std::sqrt(std::max(0., squares / double(count) - mean * mean))};
}
std::array<ChannelMatch, 3> matchColor(const Strip& tail, const Strip& next) {
    std::array<ChannelMatch, 3> result;
    for (int c = 0; c < 3; ++c) {
        const auto wanted = levels(tail, std::max(0, int(tail.size()) - 3), int(tail.size()), c);
        const auto found = levels(next, 0, std::min(3, int(next.size())), c);
        double gain = found.spread > 4 ? std::clamp(wanted.spread / found.spread, .85, 1.15) : 1;
        if (std::abs(gain - 1) < .02)
            gain = 1;
        const double offset = std::clamp(wanted.mean - found.mean * gain, -18., 18.);
        if (gain != 1 || std::abs(offset) >= .7)
            result[c] = {gain, offset};
    }
    return result;
}
StripFrame recolored(StripFrame frame, const std::array<ChannelMatch, 3>& color) {
    for (qsizetype i = 0; i < frame.size(); ++i) {
        const auto& match = color[size_t(i % 3)];
        frame[i] = char(std::clamp(
            int(std::lround(uchar(frame[i]) * match.gain + match.offset)), 0, 255));
    }
    return frame;
}

// Where a frame sits against the footage before it.
enum class Moment { Earlier, Same, New };
struct Past {
    const Strip& tail;
    double step;      // The usual change between two frames.
    double floor = 0; // What grain and redrawn detail add to every comparison.
    int reachBack() const { return std::min(memory, int(tail.size())); }
    double distance(const StripFrame& frame, int back) const {
        return std::max(0., difference(tail[tail.size() - back], frame) - floor);
    }
    Moment place(const StripFrame& frame) const {
        const double toLast = distance(frame, 1);
        double nearest = toLast;
        for (int back = 2; back <= reachBack(); ++back)
            nearest = std::min(nearest, distance(frame, back));
        // New positions of a subject differ about equally from every earlier one.
        if (nearest < .88 * toLast && toLast > .6 * step)
            return Moment::Earlier;
        return toLast < .5 * step ? Moment::Same : Moment::New;
    }
    // The closest pair shows how much detail was redrawn. When that pair is the join itself and
    // is one step apart, the continuation simply carries on.
    void measureFloor(const Strip& next, int limit) {
        double best = 1e9;
        bool atJoin = false;
        for (int i = 0; i < limit; ++i)
            for (int back = 1; back <= reachBack(); ++back)
                if (const double value = difference(tail[tail.size() - back], next[i]); value < best) {
                    best = value;
                    atJoin = i == 0 && back == 1;
                }
        floor = atJoin && best <= 1.2 * step ? 0 : best;
    }
};
struct Replay {
    int length = 0;       // Frames up to the first new moment.
    bool earlier = false; // At least one of them goes back in time.
};
Replay replayed(const Past& past, const Strip& next) {
    Replay result;
    const int limit = std::min(reach, int(next.size()));
    int end = 0, lastEarlier = -1;
    for (int i = 0; i < limit && i - end < 2; ++i) {
        const auto moment = past.place(next[i]);
        if (moment == Moment::New)
            continue;
        end = i + 1;
        if (moment == Moment::Earlier)
            lastEarlier = i;
    }
    result.earlier = lastEarlier >= 0;
    // A subject that stays where it was has come to rest. Only what goes back is a replay.
    result.length = end >= limit ? lastEarlier + 1 : end;
    return result;
}

struct Finder {
    const Strip& frames;
    std::vector<double> steps; // steps[i] is the change from frame i to frame i + 1.
    int size() const { return int(frames.size()); }
    double around(int frame) const {
        const int first = std::max(0, frame - 10), end = std::min(int(steps.size()), frame + 10);
        return median({steps.begin() + first, steps.begin() + end});
    }
    // An abrupt return to an earlier moment. A subject that turns around slows down first.
    int stepBack(int first, double step) const {
        if (first < 4 || steps[first - 1] < .8 * step || steps[first - 2] < .5 * step)
            return 0;
        const auto tail = frames.mid(std::max(0, first - memory), std::min(first, memory));
        const auto next = frames.mid(first, reach);
        Past past{tail, step};
        past.measureFloor(next, int(next.size()));
        if (past.floor > redrawn || past.place(next[0]) != Moment::Earlier)
            return 0;
        // On the way back from a turn, the frame before was already going back too.
        const auto before = tail.first(tail.size() - 1);
        if (Past{before, step, past.floor}.place(tail.last()) == Moment::Earlier)
            return 0;
        const auto replay = replayed(past, next);
        return replay.earlier && first + replay.length < size() ? replay.length : 0;
    }
    int held(int first, double step) const {
        int end = first;
        while (end < size() && end - first < 7 && steps[end - 1] < .15 * step)
            ++end;
        const int count = end - first;
        if (!count || count > 6 || end + 1 >= size() || first < 2)
            return 0;
        return steps[first - 2] > .5 * step && steps[end - 1] > .5 * step ? count : 0;
    }
    int flash(int first, double step) const {
        const double jump = steps[first - 1];
        if (jump < std::max(12., 5 * step))
            return 0;
        for (int count = 1; count <= 3 && first + count < size(); ++count)
            if (difference(frames[first - 1], frames[first + count]) < .4 * jump)
                return count;
        return 0;
    }
};
// Footage converted between frame rates holds frames on a beat, throughout.
void dropCadence(QList<Glitch>& found, int frames) {
    const auto holds = std::ranges::count(found, GlitchKind::Repeat, &Glitch::kind);
    if (holds > 2 && holds * 24 > frames)
        found.removeIf([](const Glitch& item) { return item.kind == GlitchKind::Repeat; });
}
} // namespace

Seam motionSeam(const Strip& tail, const Strip& continuation) {
    if (continuation.size() < 2)
        return {};
    Seam seam{1, {}};
    if (tail.isEmpty())
        return seam;
    seam.color = matchColor(tail, continuation);
    const double step = usualStep(tail, int(tail.size()) - memory, int(tail.size()));
    if (step < still)
        return seam;
    Strip next;
    for (int i = 0; i < std::min(reach, int(continuation.size())); ++i)
        next.append(recolored(continuation[i], seam.color));
    Past past{tail, step};
    past.measureFloor(next, int(next.size()));
    const auto replay = replayed(past, next);
    const bool starts = past.place(next[0]) == Moment::New;
    const bool advances = difference(next[1], tail.last()) > 1.3 * difference(next[0], tail.last());
    seam.skip = starts && advances && !replay.earlier ? 0 : std::max(1, replay.length);
    seam.skip = std::min(seam.skip, int(continuation.size()) - 1);
    return seam;
}

QList<Glitch> findGlitches(const Strip& frames) {
    Finder finder{frames, {}};
    for (int i = 1; i < frames.size(); ++i)
        finder.steps.push_back(difference(frames[i - 1], frames[i]));
    QList<Glitch> found;
    for (int i = 2; i + 1 < frames.size(); ++i) {
        const double step = finder.around(i);
        const auto add = [&](GlitchKind kind, int count) {
            if (count)
                found.append({kind, i, count});
            return count > 0;
        };
        const bool moving = step >= still;
        if (add(GlitchKind::Flash, finder.flash(i, step)) ||
            (moving && (add(GlitchKind::StepBack, finder.stepBack(i, step)) ||
                        add(GlitchKind::Repeat, finder.held(i, step)))))
            i += found.last().count + 1;
    }
    dropCadence(found, int(frames.size()));
    return found;
}
} // namespace aureon::media

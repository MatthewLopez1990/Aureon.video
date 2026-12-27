#include "RhythmCut.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace aureon {
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::invalid_argument(message);
}
void ordered(const std::vector<int>& frames) {
    require(std::adjacent_find(frames.begin(), frames.end(), std::greater_equal<>()) == frames.end(),
            "Place the beats in time order without repeats.");
}
void checkRange(Span range, Rate rate) {
    require(range.first >= 0 && range.end > range.first && range.end <= maxFrames &&
                rate.sampleAt(range.end) <= Sample(maxProgramSeconds) * sampleRate,
            "Choose a range inside the cut.");
}
void checkSize(size_t count) {
    require(count <= maxClips, "Too many beats. Choose a shorter range or use a wider interval.");
}
std::vector<int> boundaries(Span range, const std::vector<int>& beats) {
    ordered(beats);
    std::vector<int> result{range.first};
    for (const int beat : beats)
        if (beat > range.first && beat < range.end)
            result.push_back(beat);
    result.push_back(range.end);
    return result;
}
} // namespace

std::vector<int> beatGrid(Span range, Rate rate, double bpm, int every, int offset,
                          const std::vector<int>& hits) {
    checkRange(range, rate);
    require(every >= 1 && every <= 32, "Choose a beat interval from 1 to 32.");
    require(offset >= 0 && offset < every, "Choose a smaller offset than the beat interval.");
    std::vector<int> points;
    if (!bpm) {
        ordered(hits);
        int index = 0;
        for (const int frame : hits)
            if (frame >= range.first && frame < range.end && index++ % every == offset)
                points.push_back(frame);
    } else {
        require(std::isfinite(bpm) && bpm >= 20 && bpm <= 300, "Choose a tempo from 20 to 300 BPM.");
        const double period = 60. * rate.fps() / bpm;
        for (int beat = offset;; beat += every) {
            const int frame = range.first + int(std::lround(beat * period));
            if (frame >= range.end)
                break;
            if (points.empty() || points.back() != frame)
                points.push_back(frame);
        }
    }
    checkSize(points.size());
    return points;
}

Edits rhythmCover(const Sequence& seq, Span range, const std::vector<int>& beats,
                  const std::vector<Source>& files, const Id& prefix) {
    checkRange(range, seq.rate);
    require(range.end <= seq.length(), "Choose a range inside the cut.");
    require(!files.empty(), "Select a video in the bin.");
    const auto edges = boundaries(range, beats);
    require(edges.size() >= 3, "Add a beat inside the range.");
    checkSize(seq.clips.size() + edges.size() - 1);
    const bool picture = std::ranges::any_of(seq.clips, [](const Clip& c) { return bool(c.picture); });
    const int lane = picture ? seq.trackCount(Lane::Video) : 0;
    require(lane < videoTracks, "Free one video track for the montage.");
    Edits edits;
    if (picture)
        edits.emplace_back(AddTrack{Lane::Video});
    else
        require(!seq.video[0].locked && !seq.video[0].muted,
                "Unlock and show V1 before creating the montage.");
    if (picture || seq.video[0].name.empty())
        edits.emplace_back(LabelTrack{Lane::Video, lane, "Rhythm", 4});
    if (std::ranges::any_of(seq.video, &Track::solo))
        edits.emplace_back(TrackMix{lane, Track{false, false, true}, Lane::Video});
    std::map<Id, int> cursor;
    for (size_t i = 0; i + 1 < edges.size(); ++i) {
        const auto& file = files[i % files.size()];
        require(!file.audioOnly, "Choose picture sources for the montage.");
        const int length = edges[i + 1] - edges[i], available = file.available(seq.rate);
        require(length <= available, "A source is too short. Choose longer footage or closer beats.");
        auto& start = cursor[file.id];
        if (start > available - length)
            start = 0;
        const auto id = prefix + "-" + std::to_string(i);
        edits.emplace_back(Place{clipFrom(id, file, {start, start + length}, edges[i], lane, -1)});
        start += length;
    }
    return edits;
}

Edits rhythmSplit(const Sequence& seq, const Id& id, const std::vector<int>& beats, const Id& prefix) {
    const auto& clip = seq.get(id);
    const auto edges = boundaries({clip.lead().at, clip.lead().end()}, beats);
    require(edges.size() >= 3, "No beats fall inside the selected clip.");
    checkSize(seq.clips.size() + edges.size() - 2);
    // Use the original ID on the left. A backwards pass leaves every earlier boundary valid.
    Edits edits;
    for (size_t i = edges.size() - 2; i > 0; --i)
        edits.emplace_back(Split{id, edges[i], prefix + "-" + std::to_string(i)});
    return edits;
}
} // namespace aureon

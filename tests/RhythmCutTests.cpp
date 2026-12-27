#include "Checks.hpp"
#include "core/edit/RhythmCut.hpp"
#include <algorithm>

using namespace aureon;
namespace {
void clockGrid() {
    const auto marks = beatGrid({11, 251}, Rate(), 120, 2, 0, {});
    check(marks.size() == 10 && marks.front() == 11 && marks.back() == 227,
          "Start with the mark in frame, end before out");
    const auto half = beatGrid({0, 240}, Rate(), 120, 2, 1, {});
    check(half.front() == 12 && half.back() == 228, "Alternate offset starts one beat later");
    const auto ntsc = beatGrid({0, 30001}, Rate(30000, 1001), 60, 1, 0, {});
    check(ntsc.at(1001) == 30000, "No fractional rate drift after 1001 pulses");
    const auto peaks = beatGrid({10, 300}, Rate(), 0, 2, 0, {5, 10, 27, 45, 90, 240, 300});
    check(peaks == std::vector<int>{10, 45, 240}, "Detected hits are thinned after selecting the range");
    rejects([] { beatGrid({10, 300}, Rate(), 0, 2, 0, {45, 12}); }, "order");
    rejects([] { beatGrid({10, 300}, Rate(), 120, 0, 0, {}); }, "interval");
    rejects([] { beatGrid({10, 300}, Rate(), 1, 1, 0, {}); }, "tempo");
    rejects([] { beatGrid({10, 300}, Rate(), 90, 1, 1, {}); }, "offset");
}
void overlay() {
    const Source base{"live", Rate(), 240, true}, cutaway{"details", Rate(30), 180, true};
    auto original =
        applyEdits(Sequence("cut"), Edits{Insert{"play", base}, Marker{16, true},
                                          TrackMix{0, Track{false, false, true}, Lane::Video}});
    const Span area{24, 120};
    const std::vector<int> hits{24, 48, 72, 96};
    auto edits = rhythmCover(original, area, hits, {cutaway, base}, "layer");
    auto mix = applyEdits(original, edits);
    check(mix.length() == original.length() && mix.markers == original.markers &&
              mix.get("play") == original.get("play") && mix.clips.size() == 5 && mix.visible(1) &&
              mix.visible(0),
          "Four overlays in a new visible lane, unchanged original");
    check(!mix.at(1, 23) && !mix.at(1, 120) && mix.at(1, 24)->source == cutaway &&
              mix.at(1, 48)->source == base && mix.at(1, 72)->picture->range.first == 24 &&
              !mix.at(1, 72)->sound,
          "Rotate through the bin, advance within each file, never import sound");
    check(mix.video[1].name == "Rhythm", "A named picture track");
    const Source song{"song", Rate(), 240, true, true};
    const auto sound = applyEdits(Sequence("music"), Edits{Insert{"bed", song}});
    const auto firstPicture = applyEdits(sound, rhythmCover(sound, area, hits, {base}, "covers"));
    check(firstPicture.at(0, 24) && firstPicture.trackCount(Lane::Video) == 1 &&
              firstPicture.get("bed") == sound.get("bed"),
          "The first montage over music fills V1");
    const Source shortClip{"tiny", Rate(), 5, false};
    rejects([&] { rhythmCover(original, area, hits, {shortClip}, "tiny"); }, "short");
    rejects([&] { rhythmCover(original, {0, 241}, hits, {base}, "long"); }, "range");
    auto full = applyEdits(original, Edits{Lock{Lane::Video, true, videoTracks - 1}});
    rejects([&] { rhythmCover(full, area, hits, {base}, "full"); }, "track");
    auto split = applyEdits(original, rhythmSplit(original, "play", {0, 24, 48, 72, 240}, "parts"));
    check(split.clips.size() == 4 && split.length() == 240 && split.get("play").picture->end() == 24 &&
              split.at(0, 72)->sound->at == 72,
          "Boundary beats ignored, linked cuts at exact frames");
    const auto muted = applyEdits(original, Edits{Lock{Lane::Audio, true, 0}});
    rejects([&] { applyEdits(muted, rhythmSplit(muted, "play", {12}, "held")); }, "locked");
}
} // namespace
int main() {
    return runTests([] {
        clockGrid();
        overlay();
    });
}

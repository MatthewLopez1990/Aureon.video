#include "Checks.hpp"
#include "core/edit/PrecisionTrim.hpp"
#include <algorithm>
#include <cmath>
using namespace aureon;

namespace {
constexpr auto Slip = TrimMode::Slip, Slide = TrimMode::Slide, RollIn = TrimMode::RollIn,
               RollOut = TrimMode::RollOut;
const Source film{"film", Rate(), 200, true};
const Source silent{"silent", Rate(), 200, false};
const Source music{"music", Rate(), 200, true, true};

Sequence cut(std::vector<Clip> clips) {
    Sequence seq("cut");
    seq.clips = std::move(clips);
    validateSequence(seq);
    return seq;
}
// a, b and c butt at 50 and 100. Each has 50 spare frames before and 100 after.
Sequence three(const Source& source = film) {
    return cut({clipFrom("a", source, {50, 100}, 0), clipFrom("b", source, {50, 100}, 50),
                clipFrom("c", source, {50, 100}, 100)});
}
Clip& clip(Sequence& seq, const Id& id) {
    return *std::ranges::find(seq.clips, id, &Clip::id);
}
Sequence trimmed(const Sequence& seq, const Id& id, TrimMode mode, int delta) {
    return applyEdits(seq, precisionTrim(seq, id, mode, delta));
}
bool sits(const std::optional<Part>& part, Span range, int at) {
    return part && part->range == range && part->at == at;
}
bool both(const Clip& c, Span range, int at) {
    return sits(c.picture, range, at) && sits(c.sound, range, at);
}

void slip() {
    auto seq = three();
    auto& b = clip(seq, "b");
    b.look.motion = {{5, .2}, {40, .8}};
    b.look.fadeIn = 6;
    b.mix.volume = {{10, .5}, {50, 1}};
    b.mix.fadeOut = 8;
    check(trimLimits(seq, "b", Slip) == TrimRange{-50, 100}, "A slip is limited by its source");
    const auto later = trimmed(seq, "b", Slip, 7);
    auto expected = b;
    expected.picture->range = expected.sound->range = {57, 107};
    check(later.get("b") == expected, "Only the source range slips, with keys and fades in place");
    check(later.get("a") == seq.get("a") && later.get("c") == seq.get("c"), "Neighbors stay");
    check(trimmed(later, "b", Slip, -7).clips == seq.clips, "Slipping back restores the clip");
    check(seq.revision == 0 && later.revision == 1, "The original cut is untouched");
    rejects([&] { precisionTrim(seq, "b", Slip, 101); }, "no more frames");
    rejects([&] { precisionTrim(seq, "b", Slip, -51); }, "no more frames");

    check(sits(trimmed(three(silent), "b", Slip, -50).get("b").picture, {0, 50}, 50),
          "Picture-only slip");
    const auto song = cut({clipFrom("m", music, {20, 80}, 10)});
    check(sits(trimmed(song, "m", Slip, 120).get("m").sound, {140, 200}, 10), "Sound-only slip");
}

void slipLinks() {
    auto seq = three();
    clip(seq, "b").sound = Part{{40, 110}, 40, 1}; // J and L at once.
    check(trimLimits(seq, "b", Slip) == TrimRange{-40, 90}, "Both linked parts limit the slip");
    const auto next = trimmed(seq, "b", Slip, 10);
    check(sits(next.get("b").sound, {50, 120}, 40) && sits(next.get("b").picture, {60, 110}, 50),
          "Split sound keeps its sync");

    auto dual = cut({clipFrom("d", film, {50, 100})});
    clip(dual, "d").soundSource = Source{"boom", Rate(), 105, true};
    check(trimLimits(dual, "d", Slip) == TrimRange{-50, 5}, "A separate recording has its own end");
    clip(dual, "d").soundSource.reset();
    clip(dual, "d").soundSpeed = 50;
    rejects([&] { trimLimits(dual, "d", Slip); }, "different speed");

    auto fast = cut({clipFrom("f", film, {10, 60})});
    clip(fast, "f").speed = 200;
    check(trimLimits(fast, "f", Slip) == TrimRange{-10, 40}, "Bounds follow the retimed clock");
    clip(fast, "f").soundSpeed = 200;
    check(trimLimits(fast, "f", Slip) == TrimRange{-10, 40},
          "An explicit equal speed is not a mismatch");
}

void roll() {
    const auto seq = three();
    check(trimLimits(seq, "b", RollIn) == TrimRange{-49, 49}, "Each clip keeps one frame");
    const auto later = trimmed(seq, "b", RollIn, 10);
    check(both(later.get("a"), {50, 110}, 0) && both(later.get("b"), {60, 100}, 60) &&
              later.get("c") == seq.get("c"),
          "Rolling in later");
    const auto earlier = trimmed(seq, "b", RollOut, -10);
    check(both(earlier.get("b"), {50, 90}, 50) && both(earlier.get("c"), {40, 100}, 90),
          "Rolling out earlier");
    check(trimmed(seq, "a", RollOut, 10).clips == later.clips, "The same cut from either side");
    check(trimmed(later, "b", RollIn, -10).clips == seq.clips, "Rolling back restores the cut");

    const auto short_ = cut({clipFrom("a", film, {150, 195}, 0), clipFrom("b", film, {3, 50}, 45)});
    check(trimLimits(short_, "b", RollIn) == TrimRange{-3, 5}, "Handles limit a roll");
    rejects([&] { precisionTrim(short_, "b", RollIn, 6); }, "5 frames later");
    rejects([&] { precisionTrim(trimmed(short_, "b", RollIn, 4), "b", RollIn, 2); }, "1 frame later");
    rejects([&] { precisionTrim(short_, "b", RollIn, -4); }, "3 frames earlier");

    const auto songs = three(music);
    check(sits(trimmed(songs, "b", RollIn, -5).get("b").sound, {45, 100}, 45), "Sound-only roll");
    const auto mute = trimmed(three(silent), "b", RollOut, 5);
    check(sits(mute.get("c").picture, {55, 100}, 105) && !mute.get("c").sound, "Picture-only roll");
}

void rollSplitSound() {
    // The sound of b starts ten frames before its picture.
    auto seq = three();
    clip(seq, "a").sound->range.end = 90;
    clip(seq, "b").sound = Part{{40, 100}, 40, 0};
    const auto next = trimmed(seq, "b", RollIn, 5);
    check(sits(next.get("a").picture, {50, 105}, 0) && sits(next.get("b").picture, {55, 100}, 55),
          "The picture cut rolls");
    check(next.get("a").sound == seq.get("a").sound && next.get("b").sound == seq.get("b").sound,
          "The split sound cut stays");

    // Aligned sound on separate lanes rolls too, up to the next sound on its lane.
    auto lanes = three();
    clip(lanes, "b").sound->lane = 1;
    clip(lanes, "c").sound->lane = 1;
    lanes.clips.push_back(clipFrom("fx", music, {0, 10}, 58, -1, 0));
    check(trimLimits(lanes, "b", RollIn) == TrimRange{-49, 8}, "Another sound is in the way");
    rejects([&] { precisionTrim(lanes, "b", RollIn, 9); }, "in the way");
    check(both(trimmed(lanes, "b", RollIn, 8).get("a"), {50, 108}, 0), "Linked sound on its own lane");
}

void slide() {
    auto seq = three();
    clip(seq, "b").look.motion = {{5, .2}, {40, .8}};
    clip(seq, "b").mix.volume = {{10, .5}};
    check(trimLimits(seq, "b", Slide) == TrimRange{-49, 49}, "Neighbors keep one frame");
    const auto later = trimmed(seq, "b", Slide, 10);
    auto moved = seq.get("b");
    moved.picture->at = moved.sound->at = 60;
    check(later.get("b") == moved, "The clip moves whole");
    check(both(later.get("a"), {50, 110}, 0) && both(later.get("c"), {60, 100}, 110),
          "Neighbors give way");
    check(later.length() == seq.length(), "Nothing outside moves");
    check(trimmed(later, "b", Slide, -10).clips == seq.clips, "Sliding back restores the cut");
    check(both(trimmed(seq, "b", Slide, -10).get("c"), {40, 100}, 90), "Sliding earlier");

    check(sits(trimmed(three(silent), "b", Slide, 4).get("b").picture, {50, 100}, 54),
          "Picture-only slide");
    check(sits(trimmed(three(music), "b", Slide, 4).get("c").sound, {54, 100}, 104), "Sound-only slide");
}

void slideSplitSound() {
    // J into b and L out of b, butted on one sound lane.
    auto seq = three();
    clip(seq, "a").sound->range.end = 90;
    clip(seq, "b").sound = Part{{40, 110}, 40, 0};
    clip(seq, "c").sound = Part{{60, 100}, 110, 0};
    const auto next = trimmed(seq, "b", Slide, 5);
    check(sits(next.get("a").sound, {50, 95}, 0) && sits(next.get("b").sound, {40, 110}, 45) &&
              sits(next.get("c").sound, {65, 100}, 115),
          "Split sound edges travel with the clip");

    clip(seq, "b").sound->lane = 1;
    check(trimmed(seq, "b", Slide, 5).get("a").sound == seq.get("a").sound,
          "Sound on another lane only looks adjacent");

    // A cutaway over sound that runs on beneath it: the sound cut follows the edge it sits on.
    auto away = cut({clipFrom("a", film, {50, 100}, 0), clipFrom("b", silent, {50, 100}, 50),
                     clipFrom("c", film, {50, 100}, 100)});
    clip(away, "a").sound->range.end = 150;
    for (int delta : {-6, 6}) {
        const auto slid = trimmed(away, "b", Slide, delta);
        check(slid.get("a").sound->end() == 100 + delta && slid.get("c").sound->at == 100 + delta,
              "Continuous sound stays continuous");
    }
    clip(away, "a").sound->range.end = 100;
    clip(away, "c").sound = Part{{0, 100}, 50, 0};
    check(trimmed(away, "b", Slide, 6).get("c").sound->at == 56, "Also when the later clip leads");
}

void transitions() {
    auto seq = three();
    clip(seq, "b").dissolve = 20;
    clip(seq, "c").dissolve = 10;
    check(trimLimits(seq, "b", Slip) == TrimRange{-40, 95}, "Slip leaves the overlap frames");
    // b must keep its own 10 frames after the cut and 5 before the next one.
    check(trimLimits(seq, "b", RollIn) == TrimRange{-40, 30}, "A dissolve keeps its length");
    check(trimLimits(seq, "b", RollOut) == TrimRange{-30, 40}, "The next dissolve keeps its length");
    check(trimLimits(seq, "b", Slide) == TrimRange{-40, 40}, "Both dissolves survive a slide");

    auto fades = three();
    clip(fades, "b").look.fadeIn = 12;
    clip(fades, "b").look.fadeOut = 8;
    check(trimLimits(fades, "b", RollIn).maximum == 30, "Both picture fades count");
    clip(fades, "b").mix.fadeIn = 5;
    clip(fades, "b").mix.fadeOut = 20;
    check(trimLimits(fades, "b", RollIn).maximum == 25, "Fades are never shortened");
    rejects([&] { precisionTrim(fades, "b", RollIn, 26); }, "fades");

    auto lean = cut({clipFrom("a", music, {150, 200}, 0), clipFrom("b", music, {30, 80}, 50)});
    clip(lean, "b").mix.crossfade = 20;
    check(trimLimits(lean, "b", Slip).minimum == -10,
          "A crossfade can take all its sound from one side");
    clip(lean, "b").sound->range = {20, 41};
    check(trimLimits(lean, "a", Slip).minimum == -150, "With nothing after b it may recenter");
    lean = cut({clipFrom("a", music, {130, 180}, 0), clipFrom("b", music, {187, 200}, 50),
                clipFrom("c", music, {0, 50}, 63)});
    clip(lean, "b").mix.crossfade = 12;
    clip(lean, "c").mix.crossfade = 8;
    check(trimLimits(lean, "a", Slip).minimum == 0, "A full clip has no room to recenter");

    // Without handles only the picture dissolves. Linked sound may join in once it has some.
    auto bare = cut({clipFrom("a", film, {150, 200}, 0), clipFrom("b", film, {0, 50}, 50)});
    clip(bare, "b").dissolve = 12;
    check(trimLimits(bare, "b", Slip) == TrimRange{0, 150}, "New handles are welcome");
    clip(bare, "a").sound->lane = 1;
    bare.clips.push_back(clipFrom("m", music, {50, 100}, 0, -1, 0));
    const auto under = trimmed(bare, "m", RollOut, 5);
    check(under.get("b").picture == bare.get("b").picture && under.get("b").sound->at == 55,
          "Rolling separate sound leaves the picture of a linked neighbor");
    auto early = three();
    clip(early, "b").dissolve = 12;
    clip(early, "b").sound = Part{{40, 100}, 40, 1};
    check(trimLimits(early, "b", RollIn) == TrimRange{-44, 38},
          "Split sound takes no part in a dissolve");
    check(trimLimits(early, "b", Slip).minimum == -40, "So its early start holds nothing back");
    clip(early, "a").sound->range.end = 90;
    clip(early, "b").sound = Part{{44, 94}, 50, 1};
    check(trimLimits(early, "b", Slip).minimum == -44, "Nor does a sound that follows a gap");

    // This dissolve already runs four frames past the end of a, which must not grow.
    auto held = cut({clipFrom("a", silent, {150, 198}, 0), clipFrom("b", silent, {50, 100}, 48)});
    clip(held, "b").dissolve = 12;
    check(trimLimits(held, "b", RollIn) == TrimRange{-42, 0}, "A held last frame is not held longer");

    // No spare sound on either side: the crossfade dips through the cut and cannot move.
    auto butt = cut({clipFrom("a", music, {150, 200}, 0), clipFrom("b", music, {0, 50}, 50)});
    clip(butt, "b").mix.crossfade = 12;
    check(trimLimits(butt, "b", RollIn) == TrimRange{0, 0}, "No handles");
    check(trimLimits(butt, "b", Slip) == TrimRange{0, 0}, "Slipping would change the crossfade");
    rejects([&] { precisionTrim(butt, "b", Slip, 1); }, "crossfade");

    clip(butt, "b").mix.crossfade = 40;
    butt.clips.push_back(clipFrom("c", music, {50, 100}, 100));
    clip(butt, "c").mix.crossfade = 40;
    check(trimLimits(butt, "b", RollOut).minimum == 0, "Two crossfades already share all of b");

    // c crossfades with fx, not with the sound of the clip its picture follows.
    auto other = cut({clipFrom("a", film, {50, 100}, 0), clipFrom("c", film, {50, 100}, 50, 0, 1),
                      clipFrom("fx", music, {50, 100}, 0, -1, 1)});
    clip(other, "c").mix.crossfade = 20;
    check(trimLimits(other, "a", Slip) == TrimRange{-50, 100}, "Only a clip's own transitions limit it");

    // The crossfade joins a to another clip than the one its picture cuts to.
    auto apart = cut({clipFrom("a", film, {50, 100}, 0), clipFrom("b", silent, {50, 100}, 50),
                      clipFrom("fx", music, {50, 100}, 50, -1, 0)});
    check(trimLimits(apart, "b", RollIn) == TrimRange{-49, 0}, "Another sound blocks one way");
    clip(apart, "fx").mix.crossfade = 10;
    check(trimLimits(apart, "b", RollIn) == TrimRange{0, 0}, "A crossfade is not pulled apart");
    rejects([&] { precisionTrim(apart, "b", RollIn, -1); }, "crossfade");
}

void keys() {
    auto seq = three();
    clip(seq, "a").look.motion = {{0, 0}, {49, 1}};
    clip(seq, "b").look.motion = {{0, 0}, {49, 1}};
    clip(seq, "b").mix.volume = {{0, 0}, {50, 2}};
    const auto next = trimmed(seq, "b", RollIn, 10);
    for (int frame = 0; frame < 40; ++frame)
        check(std::abs(motionAt(next.get("b").look, frame).x -
                       motionAt(seq.get("b").look, frame + 10).x) < 1e-9,
              "Motion stays on its source frames");
    check(next.get("b").mix.volume.front() == VolumeKey{0, .4} &&
              next.get("b").mix.volume.back() == VolumeKey{40, 2},
          "Volume keeps its slope");
    check(motionAt(next.get("a").look, 30) == motionAt(seq.get("a").look, 30) &&
              motionAt(next.get("a").look, 59).x == 1,
          "A longer clip holds its last key");
}

void refusals() {
    const auto seq = three();
    rejects([&] { trimLimits(seq, "gone", Slip); }, "selected clip has changed");
    rejects([&] { precisionTrim(seq, "b", Slip, 0); }, "at least one frame");
    rejects([&] { trimLimits(seq, "b", TrimMode(9)); }, "trim mode");
    rejects([&] { trimLimits(seq, "a", RollIn); }, "start of this clip");
    rejects([&] { trimLimits(seq, "c", RollOut); }, "end of this clip");
    rejects([&] { trimLimits(seq, "a", Slide); }, "start of this clip");
    rejects([&] { trimLimits(seq, "c", Slide); }, "end of this clip");
    auto gap = seq;
    clip(gap, "c").picture->at = clip(gap, "c").sound->at = 101;
    rejects([&] { trimLimits(gap, "b", RollOut); }, "end of this clip");

    auto locked = seq;
    locked.audio[0].locked = true;
    for (auto mode : {Slip, Slide, RollIn, RollOut})
        rejects([&] { trimLimits(locked, "b", mode); }, "Unlock");
    auto beside = seq;
    clip(beside, "a").sound->lane = 3;
    beside.audio[3].locked = true;
    check(trimLimits(beside, "b", Slip).maximum == 100, "An unrelated lock does not matter");
    check(trimLimits(beside, "b", RollOut).maximum == 49, "Nor beside another cut");
    rejects([&] { trimLimits(beside, "b", RollIn); }, "neighboring");

    auto screen = seq;
    screen.video[0].locked = true;
    rejects([&] { trimLimits(screen, "b", Slip); }, "linked track");
    // Only the picture of this cut moves. The selected clip still has to be free as a whole.
    auto split = seq;
    clip(split, "a").sound = Part{{50, 90}, 0, 3};
    clip(split, "b").sound = Part{{60, 100}, 60, 0};
    split.audio[3].locked = true;
    check(trimLimits(split, "b", RollIn).maximum == 49, "Sound that stays may be locked");
    std::swap(split.audio[3], split.audio[0]);
    rejects([&] { trimLimits(split, "b", RollIn); }, "linked track");

    auto busy = cut({clipFrom("a", {"long", Rate(), 9000, false}, {0, 3000}, 0),
                     clipFrom("b", {"long", Rate(), 9000, false}, {100, 3100}, 3000)});
    for (int frame = 0; frame < 2048; ++frame)
        clip(busy, "a").look.motion.push_back({frame});
    rejects([&] { precisionTrim(busy, "b", RollIn, 1); }, "keyframes");
    auto broken = seq;
    clip(broken, "b").picture->at = 20;
    rejects([&] { trimLimits(broken, "b", Slip); }, "overlap");

    // An early sound cannot slide before the timeline, nor a late one past its end.
    auto early = seq;
    clip(early, "a").sound.reset();
    clip(early, "b").sound = Part{{10, 100}, 10, 0};
    check(trimLimits(early, "b", Slide).minimum == -10, "The timeline starts at zero");
    const int last = maxProgramSeconds * 24;
    auto late = seq;
    for (auto& c : late.clips)
        c.picture->at += last - 150, c.sound->at += last - 150;
    clip(late, "c").sound.reset();
    clip(late, "b").sound = Part{{50, 145}, last - 100, 0};
    check(trimLimits(late, "b", Slide).maximum == 5, "The timeline ends at 36 minutes");
}

// Every delta inside the limits applies and keeps the promises; the next one out is refused.
void sweep(const Sequence& seq, const Id& id, TrimMode mode) {
    const auto [low, high] = trimLimits(seq, id, mode);
    check(low <= 0 && high >= 0, "Zero is inside");
    rejects([&] { precisionTrim(seq, id, mode, low - 1); }, "earlier");
    rejects([&] { precisionTrim(seq, id, mode, high + 1); }, "later");
    for (int delta = low; delta <= high; ++delta) {
        if (delta == 0)
            continue;
        const auto next = trimmed(seq, id, mode, delta);
        check(next.length() == seq.length() && next.clips.size() == seq.clips.size(), "Same length");
        for (const auto& old : seq.clips) {
            const auto& c = next.get(old.id);
            check(pictureTransitionSpan(next, c).pre >= pictureTransitionSpan(seq, old).pre &&
                      pictureTransitionSpan(next, c).total() == pictureTransitionSpan(seq, old).total(),
                  "Dissolves survive");
            check(audioTransitionSpan(next, c).total() >= audioTransitionSpan(seq, old).total(),
                  "Crossfades survive");
            check(c.look.fadeIn == old.look.fadeIn && c.look.fadeOut == old.look.fadeOut &&
                      c.mix.fadeIn == old.mix.fadeIn && c.mix.fadeOut == old.mix.fadeOut &&
                      c.dissolve == old.dissolve && c.mix.crossfade == old.mix.crossfade,
                  "Settings survive");
            if (mode == Slip || (mode == Slide && c.id == id))
                continue;
            if (c.picture)
                check(c.picture->range.first - c.picture->at ==
                          old.picture->range.first - old.picture->at,
                      "Picture content does not move");
            if (c.sound)
                check(c.sound->range.first - c.sound->at == old.sound->range.first - old.sound->at,
                      "Sound content does not move");
        }
    }
}
void sweeps() {
    std::vector<Sequence> cuts{three(), three(silent), three(music)};
    auto joined = three();
    clip(joined, "b").dissolve = 21;
    clip(joined, "c").dissolve = 11;
    cuts.push_back(joined);
    clip(joined, "b").mix.crossfade = 15;
    clip(joined, "c").mix.crossfade = 30;
    clip(joined, "c").mix.fadeOut = 9;
    cuts.push_back(joined);
    clip(joined, "b").sound->lane = 1;
    clip(joined, "c").picture->range = {2, 52};
    clip(joined, "c").sound->range = {2, 52};
    cuts.push_back(joined);
    auto split = three();
    clip(split, "a").sound->range.end = 90;
    clip(split, "b").sound = Part{{40, 110}, 40, 0};
    clip(split, "c").sound = Part{{60, 100}, 110, 0};
    clip(split, "b").mix.crossfade = 8;
    clip(split, "c").mix.crossfade = 9;
    cuts.push_back(split);
    // Two transitions fill b, so any shift of the first one would take frames from the second.
    auto crowded = cut({clipFrom("z", silent, {0, 7}, 0), clipFrom("a", silent, {1, 13}, 7),
                        clipFrom("b", silent, {7, 18}, 19), clipFrom("c", silent, {4, 16}, 30)});
    clip(crowded, "a").dissolve = 12;
    clip(crowded, "b").dissolve = 11;
    clip(crowded, "c").dissolve = 6;
    cuts.push_back(crowded);
    crowded = cut({clipFrom("a", {"short", Rate(), 18, true, true}, {0, 9}, 0),
                   clipFrom("b", {"brief", Rate(), 20, true, true}, {0, 13}, 9),
                   clipFrom("c", music, {6, 17}, 22)});
    clip(crowded, "b").mix.crossfade = 10;
    clip(crowded, "c").mix.crossfade = 11;
    cuts.push_back(crowded);
    check(trimLimits(crowded, "b", Slide) == TrimRange{0, 0}, "More handle after a would crowd c out");
    clip(crowded, "b").sound->range = {2, 15};
    check(trimLimits(crowded, "b", Slide).minimum == -1, "The first crossfade is as long as it gets");
    for (const auto& seq : cuts)
        for (auto mode : {Slip, Slide, RollIn, RollOut})
            sweep(seq, "b", mode);
}
} // namespace

int main() {
    return runTests([] {
        slip();
        slipLinks();
        roll();
        rollSplitSound();
        slide();
        slideSplitSound();
        transitions();
        keys();
        refusals();
        sweeps();
    });
}

#include "Checks.hpp"
#include "core/edit/Sequence.hpp"
using namespace aureon;

namespace {
Source reel{"reel", Rate(), 400, true};
Clip shot(Id id, int first, int end, int at, int v = 0, int a = 0) {
    return clipFrom(std::move(id), reel, {first, end}, at, v, a);
}
Sequence scene() {
    return applyEdits(Sequence("rain"),
                      Edits{Place{shot("wide", 0, 96, 0)}, Place{shot("follow", 24, 144, 96)},
                            Place{shot("hit", 48, 120, 216)}});
}
void splitRipple() {
    auto original = scene();
    check(original.clips.size() == 3 && original.length() == 288, "Three picture and sound pairs");
    auto split = applyEdits(original, Edits{Split{"follow", 144, "end-follow"}});
    check(split.length() == 288 && split.clips.size() == 4, "A split creates no gap");
    const auto& left = split.get("follow");
    const auto& right = split.get("end-follow");
    check(left.picture->range == Span{24, 72} && right.picture->range == Span{72, 144} &&
              right.picture->at == 144 && right.sound == right.picture,
          "Source continuity on both tracks");
    auto ripple = applyEdits(split, Edits{Remove{"follow", true}});
    check(ripple.get("end-follow").picture->at == 96 && ripple.get("hit").sound->at == 168 &&
              ripple.length() == 240,
          "Ripple moves later linked pairs");
    auto ordinary = applyEdits(original, Edits{Trim{"follow", {36, 120}, false}});
    check(ordinary.get("follow").picture->at == 108 && ordinary.get("hit").picture->at == 216,
          "Ordinary trim leaves gaps");
    auto closed = applyEdits(original, Edits{Trim{"follow", {36, 120}, true}});
    check(closed.get("follow").picture->at == 96 && closed.get("hit").picture->at == 180,
          "Ripple trim closes gaps");
    rejects([&] { applyEdits(original, Edits{Split{"wide", 96, "end"}}); }, "inside");
    rejects([&] { applyEdits(original, Edits{Move{"wide", 4, 0, 0}}); }, "overlap");
    rejects([&] { applyEdits(original, Edits{Lock{Lane::Audio, true}, Remove{"wide", true}}); },
            "locked");
    check(original.length() == 288 && !original.audio[0].locked, "No partial updates");
    auto moved = applyEdits(original, Edits{Move{"hit", 5, 1, 2}});
    check(moved.get("hit").picture->lane == 1 && moved.get("hit").sound->lane == 2,
          "Reassign picture and sound");
}
void layering() {
    auto timeline = scene();
    auto alternative =
        applyEdits(timeline, Edits{Place{shot("cutaway", 12, 60, 24), Placement::Overwrite}});
    check(alternative.clips.size() == 5 && alternative.length() == 288,
          "Overwrite preserves outside edits");
    check(alternative.at(0, 23)->picture->range == Span{0, 24} &&
              alternative.at(0, 24)->id == "cutaway" &&
              alternative.at(0, 72)->picture->range == Span{72, 96},
          "Overwrite boundaries");
    auto inserted = applyEdits(timeline, Edits{Place{shot("news", 52, 76, 24), Placement::Insert}});
    check(inserted.length() == 312 && inserted.at(0, 47)->id == "news" &&
              inserted.at(0, 48)->picture->range.first == 24,
          "Insert makes room and splits underlying clip");
    auto off = applyEdits(
        timeline, Edits{SoundRange{"follow", Part{{12, 156}, 84, 1}}, SeparateAudio{"hit", "impact"},
                        Move{"impact", 240, -1, 2}, AdjustSound{"follow", Mix{.8, -.3, 8, 12}},
                        TrackMix{1, Track{false, false, true, .75, 0}}, Marker{240, true}});
    check(off.get("follow").sound->at == 84 && off.get("follow").sound->end() == 228 &&
              off.get("follow").picture->at == 96 && off.get("follow").picture->end() == 216,
          "J and L cuts");
    check(!off.get("hit").sound && !off.get("impact").picture && off.get("impact").sound->at == 240,
          "Edit sound alone");
    check(off.audible(1) && !off.audible(0), "Solo isolates the selected lane");
    check(nearestSnap(off, 236, 6, 118, "follow") == 240 &&
              nearestSnap(off, 115, 5, 118, "follow") == 118 &&
              nearestSnap(off, 117, 0, 118, "follow") == 117,
          "Snap to markers and playhead or override");
    rejects([&] { applyEdits(timeline, Edits{SoundRange{"follow", Part{{-1, 120}, 72, 1}}}); },
            "bounds");
    rejects([&] { applyEdits(timeline, Edits{SoundRange{"follow", Part{{12, 144}, 84, 0}}}); },
            "overlap");
    rejects([&] { applyEdits(timeline, Edits{AdjustSound{"wide", Mix{.8, .3, 60, 72}}}); }, "fade");
    auto recut = applyEdits(off, Edits{Lock{Lane::Audio, true, 1}});
    rejects([&] { applyEdits(recut, Edits{Remove{"wide", true}}); }, "locked");
}
void timingAndLook() {
    const Source phone{"phone", Rate(30, 1), 300, true};
    check(phone.available(Rate(24, 1)) == 240 && phone.frameAt(192, Rate(24, 1)) == 240,
          "Conform by absolute time");
    const Source ntsc{"fractional", Rate(30000, 1001), 30000, true};
    check(ntsc.available(Rate(24, 1)) == 24024, "Exact duration at dissimilar rates");
    auto timeline = scene();
    Look filter;
    filter.exposure = .5;
    filter.motion = {{0, .5, .5, 1, 0}, {48, .75, .4, 1.2, 1}};
    auto graded = applyEdits(timeline, Edits{AdjustLook{"follow", filter}});
    auto key = motionAt(graded.get("follow").look, 24);
    check(key.opacity == .5 && key.x == .625 && key.scale == 1.1, "Interpolate keyframes");
    filter.fadeIn = filter.fadeOut = 12;
    const auto faded = applyEdits(
        timeline, Edits{AdjustLook{"follow", filter}, AdjustSound{"follow", Mix{1, 0, 12, 12}}});
    for (Span range : {Span{0, 90}, Span{30, 120}}) {
        const auto cut = applyEdits(faded, Edits{Trim{"follow", range, true}}).get("follow");
        check(cut.look.fadeIn == 12 && cut.look.fadeOut == 12 && cut.mix.fadeIn == 12 &&
                  cut.mix.fadeOut == 12,
              "Trimming keeps the fades someone set");
    }
    const auto sliver = applyEdits(faded, Edits{Trim{"follow", {0, 8}, true}}).get("follow");
    check(sliver.look.fadeIn + sliver.look.fadeOut <= 8, "Fades shrink to fit a very short clip");
    const auto halves = applyEdits(faded, Edits{Split{"follow", 120, "rest"}});
    check(halves.get("follow").look.fadeOut == 0 && halves.get("rest").look.fadeIn == 0,
          "A split stays seamless");
    filter.fadeIn = filter.fadeOut = 0;
    auto pieces = applyEdits(graded, Edits{Split{"follow", 120, "second"}});
    check(motionAt(pieces.get("second").look, 0).opacity == .5, "Splitting preserves keyframe values");
    filter.exposure = std::numeric_limits<double>::quiet_NaN();
    rejects([&] { applyEdits(graded, Edits{AdjustLook{"wide", filter}}); }, "color");
    rejects([&] { applyEdits(timeline, Edits{Move{"wide", 20, 99, 0}}); }, "lane");
}
} // namespace
namespace {
void replacing() {
    const Source old{"old", Rate(), 300, true}, take{"take", Rate(), 300, false};
    const auto base = applyEdits(Sequence("r"), Edits{Place{clipFrom("a", old, {0, 60})},
                                                      Place{clipFrom("b", old, {60, 120}, 60)}});
    auto next = applyEdits(base, Edits{Replace{clipFrom("a", take, {10, 70}, 0, 0, -1)}});
    check(next.clips.front().id == "a" && next.get("a").source.id == "take" && next.length() == 120,
          "A replacement keeps its place in the film, which sets the picture size");
    rejects([&] { applyEdits(base, Edits{Replace{clipFrom("a", take, {10, 90}, 0, 0, -1)}}); },
            "overlap");
    auto locked = applyEdits(base, Edits{Lock{Lane::Video, true}});
    rejects([&] { applyEdits(locked, Edits{Replace{clipFrom("a", take, {10, 70}, 0, 0, -1)}}); },
            "locked");
}
void reordering() {
    const Source movie{"m", Rate(), 1000, true}, song{"s", Rate(), 1000, true, true};
    // A 60, B 30, gap 10, C 50 over music.
    const auto base =
        applyEdits(Sequence("r"), Edits{Place{clipFrom("a", movie, {0, 60})},
                                        Place{clipFrom("b", movie, {100, 130}, 60)},
                                        Place{clipFrom("c", movie, {200, 250}, 100)},
                                        Place{clipFrom("music", song, {0, 150}, 0, -1, 2)}});
    const auto at = [](const Sequence& s, const char* id) { return s.get(id).lead().at; };
    auto next = applyEdits(base, Edits{Reorder{"a", 20}});
    check(at(next, "b") == 0 && at(next, "a") == 30 && at(next, "c") == 100 && at(next, "music") == 0,
          "Dropping a clip past the middle of its neighbour swaps them");
    check(next.get("a").sound->at == 30 && next.get("b").sound->at == 0, "Linked sound travels along");
    next = applyEdits(base, Edits{Reorder{"a", 90}});
    check(at(next, "b") == 0 && at(next, "c") == 40 && at(next, "a") == 90 && next.length() == 150,
          "Moving to the end keeps the gap and the total length");
    next = applyEdits(base, Edits{Reorder{"c", 10}});
    check(at(next, "c") == 0 && at(next, "a") == 50 && at(next, "b") == 110, "Move to the front");
    rejects([&] { applyEdits(base, Edits{Reorder{"a", 5}}); }, "unchanged");
    rejects([&] { applyEdits(base, Edits{Reorder{"music", 5}}); }, "picture");
    auto locked = applyEdits(base, Edits{Lock{Lane::Video, true}});
    rejects([&] { applyEdits(locked, Edits{Reorder{"a", 90}}); }, "locked");
}
void linkingAndPictureRange() {
    const Source video{"video", Rate(), 200, true};
    const Source mic{"mic", Rate(), 300, true, true};
    auto base = applyEdits(Sequence("jl"), Edits{Place{clipFrom("a", video, {20, 100}, 0)},
                                                Place{clipFrom("b", video, {0, 80}, 80)}});
    // Detach -> Link round-trip on same source preserves J-cut offset and mix.
    auto mixA = Mix{.7, -.2, 6, 8};
    mixA.crossfade = 10;
    auto separated =
        applyEdits(base, Edits{SoundRange{"a", Part{{10, 110}, 0, 1}}, AdjustSound{"a", mixA},
                               SeparateAudio{"a", "a_snd"}});
    check(!separated.get("a").sound && !separated.get("a_snd").picture, "Detached pair");
    auto relinked = applyEdits(separated, Edits{LinkClips{"a", "a_snd"}});
    check(relinked.get("a").picture && relinked.get("a").sound &&
              !relinked.get("a").soundSource.has_value() && relinked.get("a").soundSpeed == 0 &&
              relinked.get("a").mix == mixA && relinked.get("a").sound->range == Span{10, 110},
          "Same-source link round-trip is lossless");
    auto again = applyEdits(relinked, Edits{SeparateAudio{"a", "a_snd2"}});
    check(!again.get("a").sound && again.get("a_snd2").source == video &&
              again.get("a_snd2").mix == mixA,
          "Re-separating restores exact standalone sound clip");

    // Cross-source link with different speed.
    auto withMic = applyEdits(again, Edits{Place{clipFrom("ext", mic, {30, 150}, 10, -1, 2)},
                                           Retime{"ext", 150, false}});
    const int extSpeed = withMic.get("ext").speed;
    const auto extPart = *withMic.get("ext").sound;
    auto cross = applyEdits(withMic, Edits{LinkClips{"a", "ext"}});
    const auto& linked = cross.get("a");
    check(linked.soundSource.has_value() && *linked.soundSource == mic &&
              linked.effectiveAudioSpeed() == extSpeed && linked.sound == extPart &&
              linked.audioAvailable(cross.rate) == withMic.get("ext").available(cross.rate),
          "Cross-source link retains separate audio source and speed");
    auto splitCross = applyEdits(cross, Edits{SeparateAudio{"a", "ext_out"}});
    check(splitCross.get("ext_out").source == mic && splitCross.get("ext_out").speed == extSpeed &&
              !splitCross.get("a").soundSource.has_value() && splitCross.get("a").soundSpeed == 0,
          "Separating cross-source clip restores original audio clip source and speed");

    // Reject invalid links.
    rejects([&] { applyEdits(relinked, Edits{LinkClips{"a", "b"}}); }, "video");
    rejects([&] { applyEdits(separated, Edits{LinkClips{"a", "a"}}); }, "same");
    rejects([&] { applyEdits(separated, Edits{LinkClips{"a_snd", "a"}}); }, "video");
    auto lockedAudio = applyEdits(separated, Edits{Lock{Lane::Audio, true, 1}});
    rejects([&] { applyEdits(lockedAudio, Edits{LinkClips{"a", "a_snd"}}); }, "locked");

    // Independent PictureRange edits picture without touching sound (L/J cut from picture side).
    auto picMoved =
        applyEdits(relinked, Edits{PictureRange{"a", Part{{28, 92}, 8, 1}}});
    check(picMoved.get("a").picture == Part{{28, 92}, 8, 1} &&
              picMoved.get("a").sound == relinked.get("a").sound,
          "PictureRange edits picture independently of linked sound");
    rejects([&] { applyEdits(relinked, Edits{PictureRange{"a", Part{{-1, 80}, 0, 0}}}); }, "bounds");
    rejects([&] { applyEdits(relinked, Edits{PictureRange{"a", Part{{20, 110}, 0, 0}}}); }, "overlap");

    // Audio crossfade validation, audioBefore, split reset, and clamp on trim.
    auto touching = applyEdits(
        Sequence("xf"),
        Edits{Place{clipFrom("s1", mic, {0, 48}, 0, -1, 0)},
              Place{clipFrom("s2", mic, {24, 72}, 48, -1, 0)}});
    check(touching.audioBefore(touching.get("s2")) == &touching.get("s1") &&
              touching.audioBefore(touching.get("s1")) == nullptr,
          "audioBefore locates preceding audio clip on same lane");
    Mix xfMix;
    xfMix.crossfade = 12;
    auto xfed = applyEdits(touching, Edits{AdjustSound{"s2", xfMix}});
    check(xfed.get("s2").mix.crossfade == 12, "Valid crossfade accepted");
    auto splitXf = applyEdits(xfed, Edits{Split{"s2", 60, "s2_r"}});
    check(splitXf.get("s2").mix.crossfade == 12 && splitXf.get("s2_r").mix.crossfade == 0,
          "Split resets crossfade on right half only");
    auto trimXf = applyEdits(xfed, Edits{Trim{"s2", {24, 32}, false}});
    check(trimXf.get("s2").mix.crossfade == 8, "Crossfade clamps to trimmed sound length");
    xfMix.crossfade = 49;
    rejects([&] { applyEdits(touching, Edits{AdjustSound{"s2", xfMix}}); }, "crossfade");
    xfMix.crossfade = -1;
    rejects([&] { applyEdits(touching, Edits{AdjustSound{"s2", xfMix}}); }, "crossfade");

    // Sequence::after, Sequence::audioAfter, pictureTransitionSpan, audioTransitionSpan.
    const Source full{"full", Rate(), 48, true};
    auto centered = applyEdits(
        Sequence("center"),
        Edits{Place{clipFrom("c1", full, {0, 36}, 0)}, Place{clipFrom("c2", full, {12, 48}, 36)},
              Place{clipFrom("c3", full, {12, 48}, 72)}});
    check(centered.after(centered.get("c1")) == &centered.get("c2") &&
              centered.after(centered.get("c3")) == nullptr &&
              centered.audioAfter(centered.get("c1")) == &centered.get("c2") &&
              centered.audioAfter(centered.get("c3")) == nullptr,
          "after and audioAfter locate following adjacent clip on same lane");
    centered = applyEdits(centered, Edits{Dissolve{"c2", 12}});
    const auto pSpan = pictureTransitionSpan(centered, centered.get("c2"));
    check(pSpan == TransitionSpan{6, 6},
          "pictureTransitionSpan centers dissolve when both clips have handles");
    // Asymmetric fallback when incoming clip starts at frame 0.
    auto noHead = applyEdits(
        Sequence("asym"),
        Edits{Place{clipFrom("a1", full, {0, 36}, 0)}, Place{clipFrom("a2", full, {0, 36}, 36)},
              Dissolve{"a2", 12}});
    check(pictureTransitionSpan(noHead, noHead.get("a2")) == TransitionSpan{0, 12},
          "pictureTransitionSpan puts full dissolve post-cut when incoming has no head handle");
    // Back-to-back dissolves clamp pre so adjacent dissolves never overlap.
    auto packed = applyEdits(
        Sequence("packed"),
        Edits{Place{clipFrom("p1", full, {0, 24}, 0)}, Place{clipFrom("p2", full, {12, 24}, 24)},
              Place{clipFrom("p3", full, {12, 36}, 36)}, Dissolve{"p2", 10}, Dissolve{"p3", 12}});
    // p2 has length 12, p2.dissolve=10 -> pre=5, post=5 -> maxPreOnPrev = 12 - 5 = 7.
    // p3.dissolve=12 -> pre=min(6,12,7)=6, post=6.
    // With p2.length=8 and p2.dissolve=8 -> p2 post=4 -> maxPreOnPrev=4, p3 pre clamped to 4.
    auto tighter = applyEdits(
        Sequence("tighter"),
        Edits{Place{clipFrom("p1", full, {0, 24}, 0)}, Place{clipFrom("p2", full, {12, 20}, 24)},
              Place{clipFrom("p3", full, {12, 36}, 32)}, Dissolve{"p2", 8}, Dissolve{"p3", 12}});
    const auto p3Span = pictureTransitionSpan(tighter, tighter.get("p3"));
    check(p3Span == TransitionSpan{4, 8},
          "Back-to-back dissolves clamp pre so adjacent dissolves do not overlap");
    // audioTransitionSpan centered with handles, and butt fallback with zero handles.
    Mix axf;
    axf.crossfade = 12;
    auto aCentered = applyEdits(centered, Edits{AdjustSound{"c2", axf}});
    check(audioTransitionSpan(aCentered, aCentered.get("c2")) == AudioJoinSpan{6, 6, true},
          "audioTransitionSpan centers overlap when both clips have handles");
    auto aButt = applyEdits(
        Sequence("abutt"),
        Edits{Place{clipFrom("b1", mic, {276, 300}, 0, -1, 0)},
              Place{clipFrom("b2", mic, {0, 24}, 24, -1, 0)}, AdjustSound{"b2", axf}});
    check(audioTransitionSpan(aButt, aButt.get("b2")) == AudioJoinSpan{12, 12, false},
          "audioTransitionSpan falls back to butt crossfade when zero handles exist");

    // planTransition: targeting Clip 1, auto-trimming full-length A/V clips, audio-only, and clear.
    const Source shortAv{"sav", Rate(), 48, true};
    auto fullPair = applyEdits(
        Sequence("pt"),
        Edits{Place{clipFrom("p1", shortAv, {0, 48}, 0)}, Place{clipFrom("p2", shortAv, {0, 48}, 48)}});
    const auto fromFirst = planTransition(fullPair, "p1", "p1", true, true, 12);
    check(fromFirst.ok && fromFirst.appliedFrames == 12 && fromFirst.trimmedFrames == 12,
          "planTransition auto-trims symmetric handles from Clip 1");
    const auto afterFromFirst = applyEdits(fullPair, fromFirst.edits);
    check(afterFromFirst.get("p2").dissolve == 12 && afterFromFirst.get("p2").mix.crossfade == 12 &&
              afterFromFirst.length() == 84,
          "planTransition applies centered A/V dissolve and crossfade across seam");
    const auto cleared = planTransition(afterFromFirst, "p1", "p1", true, true, 0);
    check(cleared.ok && !cleared.edits.empty(), "planTransition clears from Clip 1");
    const auto afterClear = applyEdits(afterFromFirst, cleared.edits);
    check(afterClear.get("p2").dissolve == 0 && afterClear.get("p2").mix.crossfade == 0,
          "planTransition clear resets dissolve and audio crossfade");
    const auto audioOnly = planTransition(fullPair, "", "p2", false, true, 10);
    check(audioOnly.ok && audioOnly.appliedFrames == 10, "planTransition handles audio-only crossfade");
    const auto afterAudioOnly = applyEdits(fullPair, audioOnly.edits);
    check(afterAudioOnly.get("p2").dissolve == 0 && afterAudioOnly.get("p2").mix.crossfade == 10,
          "Audio-only planTransition leaves picture dissolve at 0");
}
} // namespace

int main() {
    return runTests([] {
        splitRipple();
        layering();
        timingAndLook();
        reordering();
        replacing();
        linkingAndPictureRange();
    });
}

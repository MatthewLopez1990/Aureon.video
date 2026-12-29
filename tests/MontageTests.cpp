#include "Checks.hpp"
#include "core/edit/Montage.hpp"
#include <algorithm>
#include <cmath>

using namespace aureon;
namespace {
const Rate rate(24);
Clip shot(const Id& id, int frames = 240) {
    return clipFrom(id, Source{id, rate, frames, true}, {0, frames});
}
Beat beat(const Id& id, Span picture, Join join = Join::Cut, int frames = 0) {
    Beat b{shot(id), picture, join, frames};
    b.sound.room = {0, 240};
    return b;
}
Sequence placed(const std::vector<Clip>& clips) {
    Sequence seq("cut");
    Edits edits;
    for (const auto& c : clips)
        edits.emplace_back(Place{c});
    return applyEdits(seq, edits);
}
double keyed(const Clip& c, int frame) {
    const auto& keys = c.mix.volume;
    const auto right = std::ranges::lower_bound(keys, frame, {}, &VolumeKey::frame);
    if (right == keys.begin() || right == keys.end())
        return keys.empty() ? 1 : right == keys.end() ? keys.back().gain : right->gain;
    const auto left = std::prev(right);
    return std::lerp(left->gain, right->gain, double(frame - left->frame) / (right->frame - left->frame));
}
void picturesFollowEachOther() {
    const auto clips = layMontage({{beat("a", {10, 110}), beat("b", {20, 80})}}, rate);
    check(clips.size() == 2 && clips[0].picture->at == 0 && clips[0].picture->range == Span{10, 110} &&
              clips[1].picture->at == 100 && clips[1].picture->range == Span{20, 80},
          "Straight cuts keep the chosen frames and close every gap");
    placed(clips);
}
void soundsOverlapOnTwoTracks() {
    auto a = beat("a", {10, 110}), b = beat("b", {20, 80}), c = beat("c", {30, 90});
    a.sound.tail = 24;
    b.sound.lead = 12;
    b.sound.tail = 18;
    c.sound.lead = 6;
    const auto clips = layMontage({{a, b, c}}, rate);
    check(clips[0].sound->at == 0 && clips[0].sound->end() == 124, "A sound runs on under the next shot");
    check(clips[1].sound->at == 88 && clips[1].sound->range.first == 8 && clips[1].sound->end() == 178,
          "The next sound arrives first and stays in sync");
    check(clips[0].sound->lane != clips[1].sound->lane && clips[1].sound->lane != clips[2].sound->lane &&
              clips[2].sound->lane == clips[0].sound->lane,
          "Neighbours alternate between two tracks");
    check(clips[0].mix.fadeOut == 36 && clips[1].mix.fadeIn == 36,
          "Both sounds are blended for exactly as long as they overlap");
    placed(clips);
}
void joinsFindTheirHandles() {
    const auto clips =
        layMontage({{beat("a", {10, 110}), beat("b", {0, 80}, Join::Dissolve, 12)}}, rate);
    check(clips[1].dissolve == 12 && clips[1].picture->range.first == 6,
          "A shot that starts at its first frame gives up a few for the dissolve");
    const auto seq = placed(clips);
    check(pictureTransitionSpan(seq, seq.clips[1]).total() == 12, "The whole dissolve is visible");
    const auto end = layMontage({{beat("a", {10, 240}), beat("b", {40, 80}, Join::Dissolve, 12)}}, rate);
    check(end[0].picture->range.end == 234, "The outgoing shot keeps real frames to dissolve with");
    const auto brief = layMontage({{beat("a", {0, 5}), beat("b", {0, 4}, Join::Dissolve, 24)}}, rate);
    placed(brief);
    check(brief[1].dissolve <= 4, "A dissolve is never longer than its shots");
}
void chaptersCloseInBlack() {
    const auto clips = layMontage({{beat("a", {0, 100}), beat("b", {0, 80}, Join::Dip, 24)}, {}, 48, 36}, rate);
    check(clips[0].look.fadeIn == 48 && clips[0].look.fadeOut == 24 && clips[1].look.fadeIn == 12 &&
              clips[1].look.fadeOut == 36,
          "A dip fades out, holds black and fades back up");
    check(clips[1].picture->at == 112, "There is a moment of black between chapters");
    auto held = beat("b", {0, 80});
    held.pause = 21;
    check(layMontage({{beat("a", {0, 100}), held}}, rate)[1].picture->at == 121, "A pause already there is kept");
    placed(clips);
}
void soundsSlideOnlyWhenAllowed() {
    auto a = beat("a", {10, 110}), b = beat("b", {0, 100});
    b.sound.lead = 24;
    auto clips = layMontage({{a, b}}, rate);
    check(clips[1].sound->at == 100 && clips[1].sound->range.first == 0,
          "Sound in sync cannot start before it was recorded");
    b.sound.slip = true;
    clips = layMontage({{a, b}}, rate);
    check(clips[1].sound->at == 76 && clips[1].sound->range.first == 0 && clips[1].sound->end() >= 200,
          "A bed with nothing in sync slides to cover the join");
    b.picture = {150, 240};
    b.sound.lead = 0;
    b.sound.tail = 40;
    clips = layMontage({{a, b}}, rate);
    check(clips[1].sound->end() == 230 && clips[1].sound->range.end == 240,
          "A bed slides the other way to run on past its picture");
}
void speechIsWhole() {
    auto a = beat("a", {0, 100}), b = beat("b", {0, 120});
    a.sound.speech = {{60, 118}};
    b.sound.lead = 0;
    b.sound.tail = 0;
    const auto clips = layMontage({{a, b}}, rate);
    check(clips[0].sound->end() >= 118, "A line that outlasts its picture is heard to the end");
    check(clips[0].sound->end() - clips[0].mix.fadeOut >= 118, "A fade never eats a word");
    auto early = beat("c", {50, 150});
    early.sound.speech = {{40, 90}};
    const auto lead = layMontage({{beat("a", {0, 100}), early}}, rate);
    check(lead[1].sound->range.first <= 40 && lead[1].sound->range.first + lead[1].mix.fadeIn <= 40,
          "A line that begins before its picture is heard from its first word");
}
void momentsKeepTheirLevel() {
    auto a = beat("a", {0, 100}), b = beat("b", {60, 160});
    a.sound.tail = 60;
    b.sound.lead = 12;
    b.sound.keep = {{70, 76}};
    const auto clips = layMontage({{a, b}}, rate);
    check(clips[1].sound->range.first + clips[1].mix.fadeIn <= 70,
          "An impact just after a cut is not lost in a long blend");
    placed(clips);
}
void linesNeverMeet() {
    auto a = beat("a", {0, 100}), b = beat("b", {40, 140});
    a.sound.tail = 40;
    a.sound.speech = {{20, 60}, {110, 160}};
    b.sound.lead = 40;
    b.sound.speech = {{0, 20}, {60, 90}};
    const auto clips = layMontage({{a, b}}, rate);
    check(clips[0].sound->range.end <= 110 && clips[1].sound->range.first >= 20,
          "A lead or a tail stops before a line that belongs to another moment");
}
void crowdedSoundsFindRoom() {
    auto a = beat("a", {0, 100}), b = beat("b", {50, 62}), c = beat("c", {60, 160});
    a.sound.tail = 60;
    b.sound.tail = 30;
    c.sound.lead = 20;
    const auto clips = layMontage({{a, b, c}}, rate);
    check(clips[2].sound->lane != clips[0].sound->lane && clips[2].sound->lane != clips[1].sound->lane,
          "Three sounds at once use three tracks");
    placed(clips);
}
void dissolvesBlendTheirSounds() {
    const auto clips =
        layMontage({{beat("a", {10, 110}), beat("b", {20, 80}, Join::Dissolve, 12)}}, rate);
    check(clips[0].sound->end() == 106 && clips[1].sound->at == 94,
          "Sound crosses at least as long as a dissolving picture");
}
void popsAreDucked() {
    auto a = beat("a", {20, 120});
    a.sound.hush = {{70, 74}};
    const auto clip = layMontage({{a}}, rate).front();
    const int from = 70 - clip.sound->range.first;
    check(keyed(clip, from) < .1 && keyed(clip, from + 3) < .1 && keyed(clip, from + 8) == 1 &&
              keyed(clip, from - 6) == 1,
          "A click is ducked and the sound around it is left alone");
    placed({clip});
}
void echoesPlayAbove() {
    auto a = beat("a", {0, 100}), b = beat("b", {0, 100});
    a.sound.tail = b.sound.lead = 10;
    Montage m{{a, b}, {{shot("deep", 120), {0, 120}, 1, -26, .86, 36, 11}}};
    const auto clips = layMontage(m, rate);
    check(clips.size() == 3 && !clips[2].picture && clips[2].sound->at == 74 && clips[2].sound->lane == 2 &&
              clips[2].mix.fadeIn == 36 && clips[2].mix.gain == .86,
          "An echo is placed from its shot on a free track");
    m.echoes[0].beat = 0;
    check(layMontage(m, rate)[2].sound->at == 0 && layMontage(m, rate)[2].sound->range.first == 26,
          "An echo before the start of the film loses only what cannot be heard");
    placed(layMontage(m, rate));
}
void silenceAndEarlierWork() {
    auto a = beat("a", {30, 130});
    a.sound.on = false;
    a.clip.look.exposure = .3;
    a.clip.mix.volume = {{0, .5}, {100, 1.5}};
    check(!layMontage({{a}}, rate).front().sound, "A shot can play without its sound");
    a.sound.on = true;
    a.sound.gain = .5;
    const auto clip = layMontage({{a}}, rate).front();
    check(clip.look.exposure == .3 && clip.mix.gain == .5 && clip.mix.volume.size() == 2 &&
              clip.mix.volume[0].frame == 0 && clip.mix.volume[1].frame == 70,
          "Color and volume work already done on a clip stay with it");
    placed({clip});
    rejects([] { layMontage({}, rate); }, "shot");
    rejects([] { layMontage({{beat("a", {50, 50})}}, rate); }, "frame");
}
} // namespace
int main() {
    return runTests([] {
        picturesFollowEachOther();
        soundsOverlapOnTwoTracks();
        joinsFindTheirHandles();
        chaptersCloseInBlack();
        soundsSlideOnlyWhenAllowed();
        speechIsWhole();
        momentsKeepTheirLevel();
        linesNeverMeet();
        crowdedSoundsFindRoom();
        dissolvesBlendTheirSounds();
        popsAreDucked();
        echoesPlayAbove();
        silenceAndEarlierWork();
    });
}

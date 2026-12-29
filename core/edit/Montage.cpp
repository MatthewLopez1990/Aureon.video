#include "Montage.hpp"
#include <algorithm>
#include <stdexcept>

namespace aureon {
namespace {
constexpr int edge = 2;       // Frames that soften the end of any sound, too short to hear.
constexpr int breath = 3;     // Frames left around a line.
constexpr double ducked = .04;

void need(bool ok, const char* reason) {
    if (!ok)
        throw std::invalid_argument(reason);
}
bool meet(Span a, Span b) { return a.first < b.end && b.first < a.end; }
Span within(Span value, Span room) {
    const int first = std::clamp(value.first, room.first, room.end);
    return {first, std::clamp(value.end, first, room.end)};
}
// Show another stretch of a clip, reaching past what it shows now. The color, movement and volume
// already set stay with the frames they were set on.
Clip reframed(Clip clip, bool picture, Span range) {
    auto& part = picture ? clip.picture : clip.sound;
    (picture ? clip.sound : clip.picture).reset();
    const auto old = part->range;
    const Span whole{std::min(old.first, range.first), std::max(old.end, range.end)};
    for (auto& key : clip.look.motion)
        key.frame += old.first - whole.first;
    for (auto& key : clip.mix.volume)
        key.frame += old.first - whole.first;
    *part = {whole, 0, 0};
    return excerpt(std::move(clip), range.first - whole.first, range.end - whole.first);
}
Clip soundOf(Clip clip) {
    clip.source = Source(clip.audioSource());
    clip.speed = clip.effectiveAudioSpeed();
    clip.soundSource.reset();
    clip.soundSpeed = 0;
    clip.dissolve = 0;
    clip.look = {};
    return clip;
}
void duck(Mix& mix, std::vector<Span> spans, int ramp, Span heard) {
    std::ranges::sort(spans, {}, &Span::first);
    for (auto span : spans) {
        const Span low = within(span, heard);
        if (low.size() <= 0)
            continue;
        const int from = low.first - heard.first, to = low.end - heard.first;
        const auto level = [&](int frame) {
            const auto& keys = mix.volume;
            const auto right = std::ranges::lower_bound(keys, frame, {}, &VolumeKey::frame);
            if (keys.empty() || right == keys.begin() || right == keys.end())
                return keys.empty() ? 1. : right == keys.end() ? keys.back().gain : right->gain;
            const auto left = std::prev(right);
            return std::lerp(left->gain, right->gain,
                             double(frame - left->frame) / (right->frame - left->frame));
        };
        const int before = from - ramp, after = to + ramp;
        std::vector<VolumeKey> dip;
        if (before >= 0)
            dip.push_back({before, level(before)});
        dip.push_back({from, level(from) * ducked});
        dip.push_back({to, level(to) * ducked});
        if (after <= heard.size())
            dip.push_back({after, level(after)});
        std::erase_if(mix.volume, [&](const auto& k) { return k.frame >= before && k.frame <= after; });
        mix.volume.insert(mix.volume.end(), dip.begin(), dip.end());
        std::ranges::sort(mix.volume, {}, &VolumeKey::frame);
    }
}

struct Laid {
    Span picture;  // Frames of the clip.
    int at = 0;
    int dissolve = 0, fadeIn = 0, fadeOut = 0;
    Span heard;    // Frames of the recording.
    int soundAt = 0, lane = 0;
    int soundEnd() const { return soundAt + heard.size(); }
};
// Trim both sides of a dissolve until each has real frames to blend.
void joinPictures(const Montage& m, Rate rate, std::vector<Laid>& all) {
    int at = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto& beat = m.beats[i];
        auto& now = all[i];
        now.picture = beat.picture;
        const int available = beat.clip.available(rate);
        need(now.picture.first >= 0 && now.picture.end <= available && now.picture.size() > 0,
             "Every shot needs at least one frame.");
        if (i) {
            auto& before = all[i - 1];
            const int most = std::min(before.picture.size(), now.picture.size()) / 2;
            const int frames = std::clamp(beat.joinFrames, 0, std::max(1, most));
            if (beat.join == Join::Dissolve && frames > 1) {
                now.dissolve = frames;
                now.picture.first = std::max(now.picture.first, frames / 2);
                before.picture.end = std::min(before.picture.end, m.beats[i - 1].clip.available(rate) -
                                                                      (frames - frames / 2));
            } else if (beat.join == Join::Dip) {
                before.fadeOut = frames;
                now.fadeIn = frames / 2;
            }
        }
    }
    all.front().fadeIn = std::min(m.fadeUp, all.front().picture.size());
    all.back().fadeOut = std::min(m.fadeDown, all.back().picture.size());
    for (size_t i = 0; i < all.size(); ++i) {
        need(all[i].picture.size() > 0, "A shot is too short for its transitions.");
        if (i)
            at += std::max(0, m.beats[i].pause) + (m.beats[i].join == Join::Dip ? all[i].fadeIn : 0);
        all[i].at = at;
        at += all[i].picture.size();
    }
}
void spreadSound(const Beat& beat, Rate rate, int leadMin, int tailMin, Laid& now) {
    const auto& s = beat.sound;
    const Span room = within(s.room, {0, beat.clip.audioAvailable(rate)});
    const int offset = soundDrift(beat.clip);
    const Span shown{now.picture.first + offset, now.picture.end + offset};
    Span want{shown.first - std::max(s.lead, leadMin), shown.end + std::max(s.tail, tailMin)};
    for (auto line : s.speech) {
        if (meet(line, shown)) {
            want.first = std::min(want.first, line.first - breath);
            want.end = std::max(want.end, line.end + breath);
        } else if (line.end <= shown.first) {
            want.first = std::max(want.first, line.end);
        } else {
            want.end = std::min(want.end, line.first);
        }
    }
    now.soundAt = now.at + want.first - shown.first;
    if (now.soundAt < 0) {
        want.first -= now.soundAt;
        now.soundAt = 0;
    }
    int slide = 0;
    if (s.slip)
        slide = want.first < room.first ? room.first - want.first : std::min(0, room.end - want.end);
    const Span heard = within({want.first + slide, want.end + slide}, room);
    now.soundAt += heard.first - want.first - slide;
    now.heard = heard;
}
int freeLane(const std::vector<Clip>& clips, int from, int to, int first, int avoid) {
    const auto busy = [&](int lane) {
        return std::ranges::any_of(clips, [&](const Clip& c) {
            return c.sound && c.sound->lane == lane && c.sound->at < to && from < c.sound->end();
        });
    };
    for (int lane = first; lane < audioTracks; ++lane)
        if (lane != avoid && !busy(lane))
            return lane;
    throw std::invalid_argument("Too many sounds play at once.");
}
// The longest fade that leaves every line and impact at full level.
int fadeRoom(const ShotSound& s, Span heard, bool in) {
    int room = heard.size();
    for (const auto* moments : {&s.speech, &s.keep})
        for (auto span : *moments)
            if (meet(span, heard))
                room = std::min(room, in ? span.first - heard.first : heard.end - span.end);
    return std::max(0, room);
}
} // namespace

int soundDrift(const Clip& c) {
    return c.picture && c.sound
               ? c.sound->range.first - c.sound->at - c.picture->range.first + c.picture->at
               : 0;
}

std::vector<Clip> layMontage(const Montage& m, Rate rate) {
    need(!m.beats.empty(), "Choose at least one shot.");
    std::vector<Laid> all(m.beats.size());
    joinPictures(m, rate, all);
    const auto audible = [&](size_t i) {
        return m.beats[i].sound.on && m.beats[i].clip.sound && all[i].heard.size() > 0;
    };
    for (size_t i = 0; i < all.size(); ++i) {
        const int out = i + 1 < all.size() ? all[i + 1].dissolve : 0;
        if (m.beats[i].sound.on && m.beats[i].clip.sound)
            spreadSound(m.beats[i], rate, all[i].dissolve / 2, out - out / 2, all[i]);
    }
    std::vector<Clip> clips;
    int lane = 1;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto& beat = m.beats[i];
        const auto& now = all[i];
        auto clip = reframed(beat.clip, true, now.picture);
        clip.picture->at = now.at;
        clip.picture->lane = 0;
        clip.look.fadeIn = now.fadeIn;
        clip.look.fadeOut = now.fadeOut;
        clip.dissolve = now.dissolve;
        clip.soundSource = beat.clip.soundSource;
        clip.soundSpeed = beat.clip.soundSpeed;
        clip.mix = {};
        if (audible(i)) {
            const auto heard = reframed(beat.clip, false, now.heard);
            clip.sound = Part{now.heard, now.soundAt, 0};
            clip.sound->lane = lane = freeLane(clips, now.soundAt, now.soundEnd(), 0, lane);
            clip.mix = heard.mix;
            clip.mix.gain = beat.sound.gain;
            clip.mix.crossfade = 0;
            const int before = i && audible(i - 1) ? all[i - 1].soundEnd() - now.soundAt : 0;
            const int after = i + 1 < all.size() && audible(i + 1) ? now.soundEnd() - all[i + 1].soundAt : 0;
            const int in = std::min(std::max({edge, before, i ? 0 : m.fadeUp, now.fadeIn}),
                                    fadeRoom(beat.sound, now.heard, true));
            const int out = std::min(std::max({edge, after, now.fadeOut}),
                                     fadeRoom(beat.sound, now.heard, false));
            clip.mix.fadeIn = in;
            clip.mix.fadeOut = std::min(out, now.heard.size() - in);
            duck(clip.mix, beat.sound.hush, std::max(1, beat.sound.ramp), now.heard);
        } else {
            clip.soundSource.reset();
            clip.soundSpeed = 0;
        }
        clips.push_back(std::move(clip));
    }
    for (const auto& echo : m.echoes) {
        need(echo.beat >= 0 && echo.beat < int(all.size()) && echo.clip.sound, "An echo needs a shot to follow.");
        auto clip = soundOf(echo.clip);
        auto range = within(echo.range, {0, clip.audioAvailable(rate)});
        int at = all[echo.beat].at + echo.offset;
        range.first = std::min(range.end, range.first + std::max(0, -at));
        at = std::max(0, at);
        if (range.size() <= 0)
            continue;
        clip = reframed(std::move(clip), false, range);
        clip.sound->at = at;
        clip.sound->lane = freeLane(clips, at, at + range.size(), 2, -1);
        clip.mix.gain = echo.gain;
        clip.mix.fadeIn = std::clamp(echo.fadeIn, 0, range.size());
        clip.mix.fadeOut = std::clamp(echo.fadeOut, 0, range.size() - clip.mix.fadeIn);
        clips.push_back(std::move(clip));
    }
    return clips;
}
} // namespace aureon

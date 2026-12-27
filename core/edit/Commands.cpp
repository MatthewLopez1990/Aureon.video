#include "Graphics.hpp"
#include "Sequence.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace aureon {
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::invalid_argument(message);
}
void checkLock(bool locked) {
    require(!locked, "A linked track is locked. Unlock it to edit this clip.");
}
void writable(const Sequence& seq, const Clip& clip) {
    if (clip.picture) {
        require(clip.picture->lane >= 0 && clip.picture->lane < videoTracks, "Choose a picture lane.");
        checkLock(seq.video[clip.picture->lane].locked);
    }
    if (clip.sound) {
        require(clip.sound->lane >= 0 && clip.sound->lane < audioTracks, "Choose a sound lane.");
        checkLock(seq.audio[clip.sound->lane].locked);
    }
}
Clip& target(Sequence& seq, const Id& id) {
    auto it = std::ranges::find(seq.clips, id, &Clip::id);
    require(it != seq.clips.end(), "The selected clip has changed.");
    return *it;
}
void checkBounds(Span range, int available) {
    require(range.first >= 0 && range.first < range.end && range.end <= available,
            "Keep at least one frame inside the source bounds.");
}
// A new edge starts its own fade. An edge left by a split or an overwrite stays seamless.
void fitFades(auto& effect, int length) {
    effect.fadeIn = std::clamp(effect.fadeIn, 0, length);
    effect.fadeOut = std::clamp(effect.fadeOut, 0, length - effect.fadeIn);
}
void cutFades(auto& effect, int from, int length, int oldLength) {
    effect.fadeIn = std::max(0, effect.fadeIn - std::max(0, from));
    effect.fadeOut = std::max(0, effect.fadeOut - std::max(0, oldLength - from - length));
    fitFades(effect, length);
}
void adjustKeys(Look& look, int from, int length) {
    if (look.motion.empty())
        return;
    std::vector<Motion> keys;
    auto push = [&](int frame) {
        auto key = motionAt(look, frame);
        key.frame -= from;
        keys.push_back(key);
    };
    push(from);
    for (const auto& key : look.motion)
        if (key.frame > from && key.frame < from + length - 1)
            push(key.frame);
    if (length > 1)
        push(from + length - 1);
    look.motion = std::move(keys);
}
// A key at the exclusive end preserves the slope through the last sample of a split.
void cropVolume(std::vector<VolumeKey>& keys, int from, int length) {
    if (keys.empty())
        return;
    std::vector<VolumeKey> kept;
    const auto boundary = [&](int frame) {
        auto right = std::ranges::lower_bound(keys, frame, {}, &VolumeKey::frame);
        if (right == keys.begin() || right == keys.end() || right->frame == frame)
            return;
        const auto left = std::prev(right);
        const double t = double(frame - left->frame) / (right->frame - left->frame);
        kept.push_back({frame - from, std::lerp(left->gain, right->gain, t)});
    };
    boundary(from);
    for (auto k : keys)
        if (k.frame >= from && k.frame <= from + length)
            kept.push_back({k.frame - from, k.gain});
    boundary(from + length);
    if (kept.empty())
        kept.push_back({0, from > keys.back().frame ? keys.back().gain : keys.front().gain});
    keys = std::move(kept);
}
enum class Fades { Keep, Cut };
void changeRange(Clip& clip, Part& part, Span range, bool video, Fades fades) {
    const int offset = range.first - part.range.first;
    const auto adjust = [&](auto& effect) {
        if (fades == Fades::Cut)
            cutFades(effect, offset, range.size(), part.range.size());
        else
            fitFades(effect, range.size());
    };
    if (video) {
        adjust(clip.look);
        adjustKeys(clip.look, offset, range.size());
    } else {
        adjust(clip.mix);
        cropVolume(clip.mix.volume, offset, range.size());
    }
    part.range = range;
}
void crop(Clip& clip, std::optional<Part>& part, int start, int end, bool picture) {
    if (!part)
        return;
    const int a = std::max(start, part->at), b = std::min(end, part->end());
    if (a >= b) {
        part.reset();
        if (picture)
            clip.look = {};
        else
            clip.mix = {};
        return;
    }
    changeRange(clip, *part, {part->sourceFrame(a), part->sourceFrame(b)}, picture, Fades::Cut);
    part->at = a;
}
Clip portion(Clip c, int start, int end) {
    // Only a piece that keeps the original first frame still joins its old neighbour.
    if (c.picture && start > c.picture->at)
        c.dissolve = 0;
    if (c.sound && start > c.sound->at)
        c.mix.crossfade = 0;
    crop(c, c.picture, start, end, true);
    crop(c, c.sound, start, end, false);
    c.dissolve = std::min(c.dissolve, c.picture ? c.picture->range.size() : 0);
    c.mix.crossfade = std::min(c.mix.crossfade, c.sound ? c.sound->range.size() : 0);
    if (!c.picture || !c.sound) {
        c.soundSource.reset();
        c.soundSpeed = 0;
    }
    return c;
}
void shift(Clip& clip, int delta) {
    if (clip.picture)
        clip.picture->at += delta;
    if (clip.sound)
        clip.sound->at += delta;
}
void shiftFollowing(Sequence& seq, int cut, int delta, const Id& omit) {
    if (delta == 0)
        return;
    for (auto& c : seq.clips)
        if (c.id != omit && c.lead().at >= cut) {
            writable(seq, c);
            shift(c, delta);
        }
}
void edit(Sequence& seq, const Insert& cmd) {
    require(seq.clips.empty(), "The timeline is occupied. Choose a placement for the new clip.");
    require(cmd.source.frames > 0 && !cmd.source.id.empty(), "Invalid source.");
    seq.rate = seq.rateFor(cmd.source);
    auto clip = clipFrom(cmd.clip, cmd.source, {0, cmd.source.available(seq.rate)});
    writable(seq, clip);
    seq.clips.push_back(std::move(clip));
}

void edit(Sequence& seq, const Split& cmd) {
    auto& c = target(seq, cmd.clip);
    writable(seq, c);
    require(cmd.frame > c.lead().at && cmd.frame < c.lead().end(),
            "Place the playhead inside the selected clip.");
    auto right = portion(c, cmd.frame, maxFrames);
    c = portion(c, 0, cmd.frame);
    right.id = cmd.right;
    seq.clips.push_back(std::move(right));
}

bool sameLane(const std::optional<Part>& a, const std::optional<Part>& b) {
    return a && b && a->lane == b->lane;
}
void makeRoom(Sequence& seq, const Clip& addition) {
    const int cut = addition.lead().at;
    auto* underneath = addition.picture ? seq.at(addition.picture->lane, cut) : nullptr;
    if (underneath && underneath->lead().at < cut)
        edit(seq, Split{underneath->id, cut, addition.id + "-tail"});
    shiftFollowing(seq, cut, addition.lead().range.size(), {});
}

void overwrite(Sequence& seq, const Clip& addition) {
    const int start = addition.lead().at, end = addition.lead().end();
    std::vector<Clip> kept;
    int suffix = 0;
    for (const auto& c : seq.clips) {
        if (!sameLane(c.picture, addition.picture) || c.lead().at >= end || c.lead().end() <= start) {
            kept.push_back(c);
            continue;
        }
        writable(seq, c);
        auto left = portion(c, 0, start);
        auto right = portion(c, end, maxFrames);
        const bool before = left.picture || left.sound;
        if (before)
            kept.push_back(std::move(left));
        if (right.picture || right.sound) {
            if (before)
                right.id = addition.id + "-tail-" + std::to_string(++suffix);
            kept.push_back(std::move(right));
        }
    }
    seq.clips = std::move(kept);
}
void edit(Sequence& seq, const Place& cmd) {
    const auto& c = cmd.value;
    seq.rate = seq.rateFor(c.source);
    require(c.picture || c.sound, "Invalid clip.");
    if (c.picture) {
        checkBounds(c.picture->range, c.available(seq.rate));
        require(c.picture->at >= 0 && c.picture->at <= maxFrames, "Invalid placement.");
    }
    if (c.sound) {
        checkBounds(c.sound->range, c.audioAvailable(seq.rate));
        require(c.sound->at >= 0 && c.sound->at <= maxFrames, "Invalid placement.");
    }
    writable(seq, c);
    if (cmd.mode == Placement::Insert)
        makeRoom(seq, c);
    if (cmd.mode == Placement::Overwrite) {
        require(bool(c.picture), "Overwrite requires a picture clip.");
        overwrite(seq, c);
    }
    seq.clips.push_back(c);
}
void edit(Sequence& seq, const Remove& cmd) {
    const auto& clip = target(seq, cmd.clip);
    writable(seq, clip);
    const Part lead = clip.lead();
    std::erase_if(seq.clips, [&](const Clip& c) { return c.id == cmd.clip; });
    if (cmd.ripple)
        shiftFollowing(seq, lead.end(), -lead.range.size(), {});
}
void edit(Sequence& seq, const Trim& cmd) {
    auto& clip = target(seq, cmd.clip);
    writable(seq, clip);
    const int available = clip.available(seq.rate);
    checkBounds(cmd.range, available);
    const auto before = clip.lead();
    const int first = cmd.range.first - before.range.first;
    const int out = cmd.range.end - before.range.end;
    const int delta = cmd.range.size() - before.range.size();
    const bool paired = clip.picture && clip.sound;
    if (paired) {
        auto& sound = *clip.sound;
        const Span audible{sound.range.first + first, sound.range.end + out};
        checkBounds(audible, clip.audioAvailable(seq.rate));
        changeRange(clip, sound, audible, false, Fades::Keep);
        clip.mix.crossfade = std::min(clip.mix.crossfade, audible.size());
        if (!cmd.ripple)
            sound.at += first;
    }
    auto& lead = clip.picture ? *clip.picture : *clip.sound;
    changeRange(clip, lead, cmd.range, bool(clip.picture), Fades::Keep);
    clip.dissolve = std::min(clip.dissolve, cmd.range.size());
    if (!clip.picture)
        clip.mix.crossfade = std::min(clip.mix.crossfade, cmd.range.size());
    if (!cmd.ripple)
        lead.at += first;
    else
        shiftFollowing(seq, before.end(), delta, clip.id);
}
void edit(Sequence& seq, const Move& cmd) {
    auto& clip = target(seq, cmd.clip);
    writable(seq, clip);
    require(cmd.at >= 0 && cmd.at <= maxFrames, "Invalid timeline position.");
    shift(clip, cmd.at - clip.lead().at);
    if (clip.picture)
        clip.picture->lane = cmd.videoLane;
    if (clip.sound)
        clip.sound->lane = cmd.audioLane;
    writable(seq, clip);
}
void edit(Sequence& seq, const Replace& cmd) {
    auto& clip = target(seq, cmd.value.id);
    writable(seq, clip);
    writable(seq, cmd.value);
    clip = cmd.value;
}
void edit(Sequence& seq, const Reorder& cmd) {
    auto& clip = target(seq, cmd.clip);
    require(bool(clip.picture), "Choose a picture clip to reorder.");
    writable(seq, clip);
    const Part from = *clip.picture;
    const int length = from.range.size();
    int landing = from.at;
    for (auto& other : seq.clips) {
        if (other.id == clip.id || !other.picture || other.picture->lane != from.lane)
            continue;
        const auto& part = *other.picture;
        const bool after = part.at > from.at;
        // Compare against the neighbours as they lie once this clip has been lifted out.
        const int middle = part.at - (after ? length : 0) + part.range.size() / 2;
        if (after && middle <= cmd.at)
            landing = std::max(landing, part.end() - length);
        if (!after && middle > cmd.at)
            landing = std::min(landing, part.at);
    }
    for (auto& other : seq.clips) {
        if (other.id == clip.id || !other.picture || other.picture->lane != from.lane)
            continue;
        const int at = other.picture->at;
        const bool passedRight = at > from.at && at < landing + length;
        const bool passedLeft = at < from.at && at >= landing;
        if (passedRight || passedLeft) {
            writable(seq, other);
            shift(other, passedRight ? -length : length);
        }
    }
    shift(clip, landing - from.at);
}
void edit(Sequence& seq, const SoundRange& cmd) {
    auto& clip = target(seq, cmd.clip);
    require(bool(clip.sound), "This clip has no attached sound.");
    checkLock(seq.audio.at(clip.sound->lane).locked);
    require(cmd.sound.lane >= 0 && cmd.sound.lane < audioTracks, "Choose a sound lane.");
    checkLock(seq.audio[cmd.sound.lane].locked);
    checkBounds(cmd.sound.range, clip.audioAvailable(seq.rate));
    require(cmd.sound.at >= 0 && cmd.sound.at <= maxFrames, "Keep audio inside the timeline bounds.");
    changeRange(clip, *clip.sound, cmd.sound.range, false, Fades::Keep);
    clip.mix.crossfade = std::min(clip.mix.crossfade, cmd.sound.range.size());
    clip.sound = cmd.sound;
}
void edit(Sequence& seq, const PictureRange& cmd) {
    auto& clip = target(seq, cmd.clip);
    require(bool(clip.picture), "This clip has no picture.");
    checkLock(seq.video.at(clip.picture->lane).locked);
    require(cmd.picture.lane >= 0 && cmd.picture.lane < videoTracks, "Choose a picture lane.");
    checkLock(seq.video[cmd.picture.lane].locked);
    checkBounds(cmd.picture.range, clip.available(seq.rate));
    require(cmd.picture.at >= 0 && cmd.picture.at <= maxFrames,
            "Keep video inside the timeline bounds.");
    changeRange(clip, *clip.picture, cmd.picture.range, true, Fades::Keep);
    clip.dissolve = std::min(clip.dissolve, cmd.picture.range.size());
    clip.picture = cmd.picture;
}
void edit(Sequence& seq, const SeparateAudio& cmd) {
    auto& clip = target(seq, cmd.clip);
    writable(seq, clip);
    require(clip.picture && clip.sound, "Choose a video clip with linked sound.");
    auto other = clip;
    other.source = clip.audioSource();
    other.speed = clip.effectiveAudioSpeed();
    other.soundSource.reset();
    other.soundSpeed = 0;
    other.picture.reset();
    other.look = {};
    other.dissolve = 0;
    other.id = cmd.newId;
    clip.sound.reset();
    clip.soundSource.reset();
    clip.soundSpeed = 0;
    clip.mix = {};
    seq.clips.push_back(std::move(other));
}
void edit(Sequence& seq, const LinkClips& cmd) {
    require(cmd.video != cmd.audio, "Cannot link the same clip to itself.");
    auto& v = target(seq, cmd.video);
    const auto aCopy = target(seq, cmd.audio);
    writable(seq, v);
    writable(seq, aCopy);
    require(v.picture && !v.sound, "Choose a video clip without linked sound.");
    require(aCopy.sound && !aCopy.picture, "Choose an independent sound clip to attach.");
    v.sound = aCopy.sound;
    v.mix = aCopy.mix;
    v.soundSource = aCopy.source == v.source ? std::nullopt : std::optional<Source>(aCopy.source);
    v.soundSpeed = aCopy.speed == v.speed ? 0 : aCopy.speed;
    std::erase_if(seq.clips, [&](const Clip& c) { return c.id == cmd.audio; });
}
void edit(Sequence& seq, const AdjustLook& cmd) {
    auto& c = target(seq, cmd.clip);
    require(bool(c.picture), "Choose a picture clip.");
    checkLock(seq.video.at(c.picture->lane).locked);
    c.look = cmd.look;
}
void edit(Sequence& seq, const AdjustSound& cmd) {
    auto& c = target(seq, cmd.clip);
    require(bool(c.sound), "Choose a sound clip.");
    checkLock(seq.audio.at(c.sound->lane).locked);
    c.mix = cmd.mix;
}
void edit(Sequence& seq, const Relink& cmd) {
    auto original = target(seq, cmd.clip).source;
    auto replacement = cmd.source;
    replacement.id = original.id;
    require(replacement == original, "The new link has a different format or duration.");
    if (seq.canvasAnchor == original.id)
        seq.canvasAnchor = cmd.source.id;
    for (auto& clip : seq.clips) {
        if (clip.source.id == original.id)
            clip.source = cmd.source;
        if (clip.soundSource && clip.soundSource->id == original.id)
            clip.soundSource = cmd.source;
    }
}
Track& track(Sequence& seq, Lane lane, int index) {
    require(index >= 0 && index < (lane == Lane::Video ? videoTracks : audioTracks),
            "Choose an available lane.");
    return lane == Lane::Video ? seq.video[index] : seq.audio[index];
}
void edit(Sequence& seq, const Lock& cmd) {
    track(seq, cmd.lane, cmd.index).locked = cmd.locked;
}
void edit(Sequence& seq, const TrackMix& cmd) {
    auto& lane = track(seq, cmd.type, cmd.lane);
    lane.muted = cmd.track.muted;
    lane.solo = cmd.track.solo;
    lane.gain = cmd.track.gain;
    lane.pan = cmd.track.pan;
    lane.duck = cmd.track.duck;
}
void edit(Sequence& seq, const AddTrack& cmd) {
    const int count = seq.trackCount(cmd.type);
    require(count < (cmd.type == Lane::Video ? videoTracks : audioTracks),
            "Track limit reached. Reuse an empty track.");
    track(seq, cmd.type, count).keep = true;
}
void edit(Sequence& seq, const LabelTrack& cmd) {
    require(cmd.index >= 0 && cmd.index < seq.trackCount(cmd.type), "Choose an existing track.");
    auto& row = track(seq, cmd.type, cmd.index);
    row.name = cmd.name;
    row.color = cmd.color;
}
// Offset exactly one kind of media. Linked clips keep their sample and frame boundaries.
void shiftTrack(Sequence& seq, Lane type, int from, int to) {
    const auto [low, high] = std::minmax(from, to);
    const int direction = to > from ? 1 : -1;
    for (int i = low; i <= high; ++i)
        checkLock(track(seq, type, i).locked);
    for (auto& c : seq.clips) {
        auto& part = type == Lane::Audio ? c.sound : c.picture;
        if (part && part->lane >= low && part->lane <= high)
            part->lane = part->lane == from ? to : part->lane - direction;
    }
    for (int i = from; i != to; i += direction)
        std::swap(track(seq, type, i), track(seq, type, i + direction));
}
void edit(Sequence& seq, const ShiftTrack& cmd) {
    const int count = seq.trackCount(cmd.type);
    require(cmd.from >= 0 && cmd.from < count && cmd.to >= 0 && cmd.to < count && cmd.from != cmd.to,
            "Choose a different existing track.");
    const auto prior = cmd.type == Lane::Video ? seq.canvasSource() : Id{};
    shiftTrack(seq, cmd.type, cmd.from, cmd.to);
    if (!prior.empty() && seq.canvasSource() != prior)
        seq.canvasAnchor = prior;
    track(seq, cmd.type, count - 1).keep = true;
}
void edit(Sequence& seq, const RemoveTrack& cmd) {
    const int count = seq.trackCount(cmd.type);
    require(count > 1, "Leave at least one track of each kind.");
    require(cmd.index >= 0 && cmd.index < count, "Choose an existing track.");
    require(std::ranges::none_of(seq.clips,
                                 [&](const Clip& clip) {
                                     const auto& part =
                                         cmd.type == Lane::Audio ? clip.sound : clip.picture;
                                     return part && part->lane == cmd.index;
                                 }),
            "Only an empty track can be removed. Move its clips first.");
    shiftTrack(seq, cmd.type, cmd.index, count - 1);
    track(seq, cmd.type, count - 1) = {};
    if (count > 2 && seq.trackCount(cmd.type) < count - 1)
        track(seq, cmd.type, count - 2).keep = true;
}
void edit(Sequence& seq, const AddMarkers& cmd) {
    require(cmd.frames.size() <= maxClips, "Too many markers. Use a wider beat interval.");
    const auto end = seq.length();
    for (const int frame : cmd.frames)
        require(frame >= 0 && frame <= end, "Add a marker inside the sequence.");
    seq.markers.insert(seq.markers.end(), cmd.frames.begin(), cmd.frames.end());
    std::ranges::sort(seq.markers);
    const auto duplicates = std::ranges::unique(seq.markers);
    seq.markers.erase(duplicates.begin(), duplicates.end());
}
void edit(Sequence& seq, const Marker& cmd) {
    if (cmd.add)
        edit(seq, AddMarkers{{cmd.frame}});
    else {
        std::erase(seq.markers, cmd.frame);
        seq.markerNotes.erase(cmd.frame);
    }
}
void edit(Sequence& seq, const NoteMarker& cmd) {
    require(std::ranges::binary_search(seq.markers, cmd.frame), "Select an existing marker.");
    if (cmd.note == MarkerNote{})
        seq.markerNotes.erase(cmd.frame);
    else
        seq.markerNotes[cmd.frame] = cmd.note;
}

int rescale(int value, int from, int to) {
    return int((Sample(value) * from + to / 2) / to);
}
// A fitted edit must remain within the original source interval. Round both edges
// inward so the first or last frame cannot come from a neighboring scene.
std::optional<Span> fittedSpan(Span range, int before, int speed, int frames) {
    const Sample first = (Sample(range.first) * before + speed - 1) / speed;
    const Sample limit = Sample(range.end) * before / speed;
    if (frames < 1 || first + frames > std::min<Sample>(maxFrames, limit))
        return {};
    return Span{int(first), int(first + frames)};
}
int soundRate(const Clip& clip, int speed) {
    return clip.soundSpeed ? std::clamp(rescale(clip.soundSpeed, speed, clip.speed), minSpeed, maxSpeed)
                           : speed;
}
bool followsDuration(const Clip& c) {
    return c.sound && c.sound->range.size() == c.lead().range.size();
}
void retime(Part& part, int available, int before, int speed, int target) {
    if (target) {
        const auto range = fittedSpan(part.range, before, speed, target);
        require(range && range->end <= available, "This duration falls outside the source.");
        part.range = *range;
        return;
    }
    const int length = std::max(1, rescale(part.range.size(), before, speed));
    const int first = std::min(rescale(part.range.first, before, speed), available - 1);
    part.range = {first, std::min(available, first + length)};
}
void retimeLook(Look& look, int length, int from, int to) {
    look.fadeIn = std::min(look.fadeIn, length);
    look.fadeOut = std::min(look.fadeOut, length - look.fadeIn);
    std::vector<Motion> keys;
    for (auto key : look.motion) {
        key.frame = std::min(rescale(key.frame, from, to), length - 1);
        if (!keys.empty() && keys.back().frame == key.frame)
            keys.back() = key;
        else
            keys.push_back(key);
    }
    look.motion = std::move(keys);
}
void edit(Sequence& seq, const Retime& cmd) {
    require(cmd.speed >= minSpeed && cmd.speed <= maxSpeed, "Choose a speed from 25% to 400%.");
    auto& clip = target(seq, cmd.clip);
    writable(seq, clip);
    const auto before = clip.lead();
    const int old = clip.speed;
    const int oldSoundSpeed = clip.effectiveAudioSpeed();
    const int newSoundSpeed = soundRate(clip, cmd.speed);
    const int soundTarget = followsDuration(clip) ? cmd.fittedFrames : 0;
    clip.speed = cmd.speed;
    if (clip.picture) {
        retime(*clip.picture, clip.available(seq.rate), old, clip.speed, cmd.fittedFrames);
        retimeLook(clip.look, clip.picture->range.size(), old, cmd.speed);
        clip.dissolve = std::min(clip.dissolve, clip.picture->range.size());
    }
    if (clip.sound) {
        auto& sound = *clip.sound;
        clip.soundSpeed = newSoundSpeed == clip.speed ? 0 : newSoundSpeed;
        const int lag = sound.at - before.at;
        retime(sound, clip.audioAvailable(seq.rate), oldSoundSpeed, newSoundSpeed, soundTarget);
        sound.at = before.at + (lag < 0 ? -rescale(-lag, old, cmd.speed) : rescale(lag, old, cmd.speed));
        std::vector<VolumeKey> keys;
        for (auto k : clip.mix.volume) {
            k.frame = std::min(rescale(k.frame, oldSoundSpeed, newSoundSpeed), sound.range.size());
            if (!keys.empty() && keys.back().frame == k.frame)
                keys.pop_back();
            keys.push_back(k);
        }
        clip.mix.volume = std::move(keys);
        clip.mix.fadeIn = std::min(clip.mix.fadeIn, sound.range.size());
        clip.mix.fadeOut = std::min(clip.mix.fadeOut, sound.range.size() - clip.mix.fadeIn);
        clip.mix.crossfade = std::min(clip.mix.crossfade, sound.range.size());
    }
    const int delta = clip.lead().range.size() - before.range.size();
    if (cmd.ripple)
        shiftFollowing(seq, before.end(), delta, clip.id);
}
void edit(Sequence& seq, const Dissolve& cmd) {
    auto& clip = target(seq, cmd.clip);
    require(bool(clip.picture), "Choose a picture clip.");
    writable(seq, clip);
    require(cmd.frames >= 0 && cmd.frames <= clip.picture->range.size(),
            "Choose a dissolve no longer than its clip.");
    clip.dissolve = cmd.frames;
}
void edit(Sequence& seq, const SetLayers& cmd) {
    seq.layers = cmd.values;
    nameLayers(seq.layers);
}
void edit(Sequence& seq, const SetLimiter& cmd) {
    seq.limiter = cmd.on;
}
void edit(Sequence& seq, const SetFrame& cmd) {
    seq.frame = cmd.frame;
}
void edit(Sequence& seq, const SetCaptions& cmd) {
    seq.captions = cmd.captions;
}

// Maps program time from before a cut to after it.
class Removal {
  public:
    Removal(const std::vector<Span>& removed, int length) : spans(removed) {
        int previous = 0, total = 0;
        for (auto s : spans) {
            require(s.first >= previous && s.end > s.first && s.end <= length,
                    "Choose separate time ranges inside the cut.");
            previous = s.end;
            total += s.size();
        }
        require(!spans.empty(), "Choose a time range to remove.");
        require(total < length, "Keep some of the cut. The whole timeline was selected.");
    }
    int map(int frame) const {
        int gone = 0;
        for (auto s : spans)
            if (s.first < frame)
                gone += std::min(frame, s.end) - s.first;
        return frame - gone;
    }
    bool moves(int start, int end) const { return map(start) != start || map(end) != end; }
    std::vector<Span> kept(int start, int end) const {
        std::vector<Span> pieces;
        for (auto s : spans) {
            if (s.end <= start)
                continue;
            if (s.first >= end)
                break;
            if (s.first > start)
                pieces.push_back({start, s.first});
            start = s.end;
        }
        if (start < end)
            pieces.push_back({start, end});
        return pieces;
    }

  private:
    const std::vector<Span>& spans;
};
int startOf(const Clip& c) {
    return std::min(c.picture ? c.picture->at : maxFrames, c.sound ? c.sound->at : maxFrames);
}
// Music keeps its own length. It only gives way to the end of the film or the next cue.
void settleBeds(std::vector<Clip>& beds, int oldEnd, int newEnd, const Removal& cut) {
    std::ranges::sort(beds, {}, [](const Clip& c) { return std::pair(c.sound->lane, c.sound->at); });
    for (auto& c : beds) {
        const bool inside = c.sound->end() <= oldEnd;
        c.sound->at = cut.map(c.sound->at);
        if (inside)
            c = portion(std::move(c), 0, newEnd);
    }
    std::erase_if(beds, [](const Clip& c) { return !c.sound; });
    for (size_t i = 1; i < beds.size(); ++i)
        if (beds[i - 1].sound->lane == beds[i].sound->lane)
            beds[i - 1] = portion(std::move(beds[i - 1]), 0, beds[i].sound->at);
    std::erase_if(beds, [](const Clip& c) { return !c.sound; });
}
void edit(Sequence& seq, const CutTime& cmd) {
    const Removal cut(cmd.spans, seq.length());
    std::vector<Clip> next, beds;
    int oldEnd = 0, newEnd = 0, suffix = 0;
    for (const auto& c : seq.clips) {
        const int start = startOf(c), end = c.end();
        if (cut.moves(start, end))
            writable(seq, c);
        if (!c.picture && std::ranges::find(cmd.continuous, c.id) != cmd.continuous.end()) {
            beds.push_back(c);
            continue;
        }
        oldEnd = std::max(oldEnd, end);
        bool first = true;
        for (auto keep : cut.kept(start, end)) {
            auto piece = portion(c, keep.first, keep.end);
            if (!piece.picture && !piece.sound)
                continue;
            shift(piece, cut.map(keep.first) - keep.first);
            if (!std::exchange(first, false))
                piece.id = cmd.base + "-" + std::to_string(++suffix);
            newEnd = std::max(newEnd, piece.end());
            next.push_back(std::move(piece));
        }
    }
    settleBeds(beds, oldEnd, newEnd, cut);
    next.insert(next.end(), beds.begin(), beds.end());
    seq.clips = std::move(next);
    for (auto& layer : seq.layers)
        layer.span = {cut.map(layer.span.first), cut.map(layer.span.end)};
    std::erase_if(seq.layers, [](const auto& layer) { return layer.span.size() <= 0; });
    // If two cues collapse onto the same cut, keep the first labelled cue.
    std::map<int, MarkerNote> notes;
    for (const auto& [frame, note] : seq.markerNotes)
        notes.try_emplace(cut.map(frame), note);
    seq.markerNotes = std::move(notes);
    for (int& marker : seq.markers)
        marker = cut.map(marker);
    const auto repeats = std::ranges::unique(seq.markers);
    seq.markers.erase(repeats.begin(), repeats.end());
}
} // namespace

Retime Retime::fit(const Clip& item, int frames, bool ripple) {
    require(frames > 0 && frames <= maxFrames, "Choose a positive duration in frames.");
    const auto range = item.lead().range;
    require(range.size() != frames, "It already lasts that long.");
    const Sample span = Sample(range.size()) * item.speed;
    require(span >= Sample(frames) * minSpeed && span <= Sample(frames) * maxSpeed,
            "Choose a duration the clip can reach at 25% to 400% speed.");
    // Speeds are stored as whole percents. Use the fastest one that supplies the
    // full requested span, including a linked recording with its own speed.
    for (int rate = int(span / frames); rate >= minSpeed; --rate) {
        if (!fittedSpan(range, item.speed, rate, frames))
            continue;
        if (followsDuration(item) &&
            !fittedSpan(item.sound->range, item.effectiveAudioSpeed(), soundRate(item, rate), frames))
            continue;
        return {item.id, rate, ripple, frames};
    }
    throw std::invalid_argument(
        "No whole-percent speed fits both source edges. Try a shorter duration.");
}
int Retime::edgeTrim(const Clip& before) const {
    return fittedFrames
               ? std::max(0, rescale(before.lead().range.size(), before.speed, speed) - fittedFrames)
               : 0;
}

Clip excerpt(Clip clip, int start, int end) {
    require(start >= 0 && end > start && end <= clip.end(), "Invalid excerpt.");
    return portion(std::move(clip), start, end);
}

Sequence applyEdits(const Sequence& before, const Edits& edits) {
    validateSequence(before);
    require(!edits.empty(), "The edit group is empty.");
    require(edits.size() <= maxClips * 2, "The edit group is too large.");
    auto next = before;
    for (const auto& operation : edits) {
        const bool established = next.retainedClock || !next.clips.empty();
        std::visit([&](const auto& value) { edit(next, value); }, operation);
        next.retainedClock = established && next.clips.empty();
        // Simple appends are checked in one sorted pass at the end, even for a long rough cut.
        if (!std::holds_alternative<Place>(operation))
            validateSequence(next);
    }
    if (!next.canvasAnchor.empty() && next.canvasSource() != next.canvasAnchor)
        next.canvasAnchor.clear();
    require(next != before, "The sequence is unchanged.");
    ++next.revision;
    validateSequence(next);
    return next;
}
} // namespace aureon

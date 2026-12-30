#include "Sequence.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>

namespace aureon {
namespace {
void require(bool condition, const char* message) {
    if (!condition)
        throw std::invalid_argument(message);
}
void checkFrame(int frame) {
    require(frame >= 0 && frame <= maxFrames, "Invalid frame index.");
}
} // namespace

Rate::Rate(int numerator, int denominator) {
    require(numerator > 0 && denominator > 0, "Invalid frame rate.");
    const int divisor = std::gcd(numerator, denominator);
    n = numerator / divisor;
    d = denominator / divisor;
    require(d <= 10000 && n >= d && n <= 120 * d, "Supported frame rates range from 1 to 120 fps.");
}

Sample Rate::sampleAt(int frame) const {
    checkFrame(frame);
    return (Sample(frame) * sampleRate * d + n / 2) / n;
}

int Rate::frameAt(Sample sample) const {
    require(sample >= 0 && sample <= sampleAt(maxFrames), "Invalid sample position.");
    // Invert rounded absolute boundaries, including non-integer samples per frame.
    return int(((sample + 1) * n - 1 - n / 2) / (Sample(sampleRate) * d));
}

std::string Rate::timecode(int frame) const {
    checkFrame(frame);
    const auto nominal = int(std::round(fps()));
    const int seconds = frame / nominal;
    std::ostringstream out;
    out << std::setfill('0') << std::setw(2) << seconds / 3600 << ':' << std::setw(2)
        << seconds / 60 % 60 << ':' << std::setw(2) << seconds % 60 << ':'
        << std::setw(nominal > 100 ? 3 : 2) << frame % nominal;
    return out.str();
}

void validateBase(const Sequence& seq, const Id& expectedId, Revision expectedRevision) {
    require(seq.id == expectedId, "A different sequence is open.");
    require(seq.revision == expectedRevision, "This edit was based on an older revision. Try again.");
}

int Source::available(Rate project) const {
    checkFrame(frames);
    const auto top = Sample(frames) * rate.denominator() * project.numerator();
    const auto bottom = Sample(rate.numerator()) * project.denominator();
    return int(std::min<Sample>(maxFrames, (top + bottom - 1) / bottom));
}
int Source::frameAt(int position, Rate project) const {
    checkFrame(position);
    const auto top = Sample(position) * project.denominator() * rate.numerator();
    const auto bottom = Sample(rate.denominator()) * project.numerator();
    return int(std::min<Sample>(frames - 1, top / bottom));
}
Clip clipFrom(Id id, Source source, Span range, int at, int videoLane, int audioLane) {
    Clip result{std::move(id), std::move(source), {}, {}, {}, {}, {}};
    if (!result.source.audioOnly && videoLane >= 0)
        result.picture = Part{range, at, videoLane};
    if (result.source.hasAudio && audioLane >= 0)
        result.sound = Part{range, at, audioLane};
    return result;
}
int Clip::end() const {
    return std::max(picture ? picture->end() : 0, sound ? sound->end() : 0);
}
int Clip::available(Rate project) const {
    const auto natural = source.available(project);
    return speed == 100 ? natural : int(std::clamp<Sample>(Sample(natural) * 100 / speed, 1, maxFrames));
}
int Clip::audioAvailable(Rate project) const {
    const auto natural = audioSource().available(project);
    const int rate = effectiveAudioSpeed();
    return rate == 100 ? natural : int(std::clamp<Sample>(Sample(natural) * 100 / rate, 1, maxFrames));
}
int Clip::frameAt(int position, Rate project) const {
    return source.frameAt(int(Sample(position) * speed / 100), project);
}
int Sequence::length() const {
    int last = 0;
    for (const auto& clip : clips)
        last = std::max(clip.end(), last);
    return last;
}
bool Sequence::hasAudio() const {
    return std::ranges::any_of(clips, [](const auto& clip) { return bool(clip.sound); });
}
Id Sequence::canvasSource() const {
    const Clip* lowest = nullptr;
    for (const auto& clip : clips) {
        if (!clip.picture)
            continue;
        if (clip.source.id == canvasAnchor)
            return canvasAnchor;
        if (!lowest || clip.picture->lane < lowest->picture->lane)
            lowest = &clip;
    }
    return lowest ? lowest->source.id : Id{};
}
int Sequence::trackCount(Lane type) const {
    const bool sound = type == Lane::Audio;
    int count = 1;
    for (const auto& clip : clips) {
        const auto& part = sound ? clip.sound : clip.picture;
        if (part) {
            require(part->lane >= 0 && part->lane < (sound ? audioTracks : videoTracks),
                    "Invalid track index.");
            count = std::max(count, part->lane + 1);
        }
    }
    for (int i = (sound ? audioTracks : videoTracks) - 1; i >= count; --i)
        if ((sound ? audio[i] : video[i]) != Track{})
            return i + 1;
    return count;
}
namespace {
bool enabled(const auto& tracks, int index) {
    const auto& lane = tracks.at(index);
    return !lane.muted && (lane.solo || !std::ranges::any_of(tracks, &Track::solo));
}
} // namespace
bool Sequence::audible(int lane) const {
    return enabled(audio, lane);
}
bool Sequence::visible(int lane) const {
    return enabled(video, lane);
}
bool Sequence::locked(const Clip& clip) const {
    return (clip.picture && video[size_t(clip.picture->lane)].locked) || (clip.sound && audio[size_t(clip.sound->lane)].locked);
}
const Clip* Sequence::find(const Id& id) const {
    const auto it = std::ranges::find(clips, id, &Clip::id);
    return it == clips.end() ? nullptr : &*it;
}
const Clip& Sequence::get(const Id& id) const {
    auto* c = find(id);
    if (!c)
        throw std::invalid_argument("The selected clip has changed.");
    return *c;
}
const Clip* Sequence::at(int lane, int frame) const {
    for (const auto& c : clips)
        if (c.picture && c.picture->lane == lane && c.picture->covers(frame))
            return &c;
    return nullptr;
}
const Clip* Sequence::before(const Clip& clip) const {
    if (!clip.picture)
        return nullptr;
    for (const auto& c : clips)
        if (c.id != clip.id && c.picture && c.picture->lane == clip.picture->lane &&
            c.picture->end() == clip.picture->at)
            return &c;
    return nullptr;
}
const Clip* Sequence::after(const Clip& clip) const {
    if (!clip.picture)
        return nullptr;
    for (const auto& c : clips)
        if (c.id != clip.id && c.picture && c.picture->lane == clip.picture->lane &&
            c.picture->at == clip.picture->end())
            return &c;
    return nullptr;
}
const Clip* Sequence::audioBefore(const Clip& clip) const {
    if (!clip.sound)
        return nullptr;
    for (const auto& c : clips)
        if (c.id != clip.id && c.sound && c.sound->lane == clip.sound->lane &&
            c.sound->end() == clip.sound->at)
            return &c;
    return nullptr;
}
const Clip* Sequence::audioAfter(const Clip& clip) const {
    if (!clip.sound)
        return nullptr;
    for (const auto& c : clips)
        if (c.id != clip.id && c.sound && c.sound->lane == clip.sound->lane &&
            c.sound->at == clip.sound->end())
            return &c;
    return nullptr;
}
namespace {
TransitionSpan rawPictureSpan(const Sequence& seq, const Clip& incoming, int maxPre) {
    if (!incoming.picture || incoming.dissolve <= 0)
        return {};
    const auto* prev = seq.before(incoming);
    if (!prev || !prev->picture)
        return {};
    const int d = std::min(incoming.dissolve, incoming.picture->range.size());
    const int pre = std::min({d / 2, incoming.picture->range.first, maxPre});
    const int post = std::min(d - pre, incoming.picture->range.size());
    return {pre, post};
}
AudioJoinSpan rawAudioSpan(const Sequence& seq, const Clip& incoming, int maxPre) {
    if (!incoming.sound)
        return {};
    const Clip* prev = nullptr;
    int d = 0;
    const bool explicitXf = incoming.mix.crossfade > 0;
    if (explicitXf) {
        prev = seq.audioBefore(incoming);
        d = incoming.mix.crossfade;
    } else if (incoming.dissolve > 0 && incoming.picture) {
        const auto* candidate = seq.before(incoming);
        if (candidate && candidate->sound && candidate->picture &&
            incoming.sound->at == incoming.picture->at &&
            candidate->sound->end() == candidate->picture->end()) {
            prev = candidate;
            d = incoming.dissolve;
        }
    }
    if (!prev || !prev->sound || d <= 0)
        return {};
    const int spareIn = incoming.sound->range.first;
    const int spareOut = prev->audioAvailable(seq.rate) - prev->sound->range.end;
    const int prevLen = prev->sound->range.size();
    const int incomingLen = incoming.sound->range.size();
    if (spareIn > 0 || spareOut > 0) {
        int pre = std::min({d / 2, spareIn, maxPre});
        int post = std::min({d - pre, spareOut, incomingLen});
        if (pre + post < d)
            pre = std::min({d - post, spareIn, maxPre});
        if (pre + post > 0)
            return {pre, post, true};
    }
    if (explicitXf) {
        const int len = std::min({d, prevLen, incomingLen});
        if (len > 0)
            return {len, len, false};
    }
    return {};
}
} // namespace
TransitionSpan pictureTransitionSpan(const Sequence& seq, const Clip& incoming) {
    if (!incoming.picture || incoming.dissolve <= 0)
        return {};
    const auto* prev = seq.before(incoming);
    if (!prev || !prev->picture)
        return {};
    const auto prevSpan = rawPictureSpan(seq, *prev, prev->picture->range.first);
    const int maxPreOnPrev = std::max(0, prev->picture->range.size() - prevSpan.post);
    return rawPictureSpan(seq, incoming, maxPreOnPrev);
}
AudioJoinSpan audioTransitionSpan(const Sequence& seq, const Clip& incoming) {
    if (!incoming.sound)
        return {};
    const Clip* prev = incoming.mix.crossfade > 0 ? seq.audioBefore(incoming)
                       : incoming.dissolve > 0    ? seq.before(incoming)
                                                  : nullptr;
    if (!prev || !prev->sound)
        return {};
    const auto prevSpan = rawAudioSpan(seq, *prev, prev->sound->range.first);
    const int maxPreOnPrev =
        prevSpan.overlap ? std::max(0, prev->sound->range.size() - prevSpan.post) : prev->sound->range.size();
    return rawAudioSpan(seq, incoming, maxPreOnPrev);
}

double volumeAt(const std::vector<VolumeKey>& keys, double frame) {
    const auto right = std::ranges::lower_bound(keys, frame, {}, [](const VolumeKey& k) { return double(k.frame); });
    if (keys.empty() || right == keys.end())
        return keys.empty() ? 1 : keys.back().gain;
    if (right == keys.begin())
        return right->gain;
    const auto left = std::prev(right);
    return std::lerp(left->gain, right->gain, (frame - left->frame) / (right->frame - left->frame));
}
Motion motionAt(const Look& look, int frame) {
    const auto& keys = look.motion;
    if (keys.empty())
        return {frame};
    auto next = std::ranges::lower_bound(keys, frame, {}, &Motion::frame);
    auto value = next == keys.end() ? keys.back() : *next;
    if (next != keys.begin() && next != keys.end() && next->frame != frame) {
        const auto& prev = *(next - 1);
        const double t = double(frame - prev.frame) / (next->frame - prev.frame);
        value = {frame, std::lerp(prev.x, next->x, t), std::lerp(prev.y, next->y, t),
                 std::lerp(prev.scale, next->scale, t), std::lerp(prev.opacity, next->opacity, t)};
    }
    value.frame = frame;
    return value;
}
int freeAudioLane(const Sequence& seq, int start, int end, int preferred, const Id& omit) {
    for (int i = 0; i < audioTracks; ++i) {
        int lane = (std::clamp(preferred, 0, audioTracks - 1) + i) % audioTracks;
        if (seq.audio[lane].locked)
            continue;
        const auto busy = std::ranges::any_of(seq.clips, [&](const auto& c) {
            return c.id != omit && c.sound && c.sound->lane == lane && c.sound->end() > start &&
                   c.sound->at < end;
        });
        if (!busy)
            return lane;
    }
    throw std::invalid_argument(
        "All sound lanes here are busy or locked. Move a sound or unlock a lane.");
}
int independentAudioLane(const Sequence& seq, int start, int end) {
    std::array<bool, audioTracks> used{};
    for (const auto& clip : seq.clips)
        if (clip.sound)
            used.at(clip.sound->lane) = true;
    for (int index = 0; index < audioTracks; ++index)
        if (!used[index] && !seq.audio[index].locked)
            return index;
    return freeAudioLane(seq, start, end);
}
int nearestSnap(const Sequence& seq, int candidate, int tolerance, int playhead, const Id& omit) {
    if (tolerance <= 0)
        return candidate;
    int best = candidate;
    auto visit = [&](int point) {
        const auto d = std::abs(Sample(point) - candidate);
        if (point >= 0 && d <= tolerance) {
            best = point;
            tolerance = int(d) - 1;
        }
    };
    visit(playhead);
    visit(0);
    for (int m : seq.markers)
        visit(m);
    for (const auto& c : seq.clips)
        if (c.id != omit) {
            for (const auto& part : {c.picture, c.sound})
                if (part) {
                    visit(part->at);
                    visit(part->end());
                }
        }
    return best;
}

namespace {
bool within(double value, double lo, double hi) {
    return value >= lo && value <= hi;
}
void validateMix(double gain, double pan) {
    require(within(gain, 0, 4) && within(pan, -1, 1), "Choose a valid volume and pan.");
}
void fades(int in, int out, int frames) {
    require(in >= 0 && out >= 0 && Sample(in) + out <= frames, "Shorten the fades to fit the clip.");
}
void validateLook(const Look& look, int length) {
    require(within(look.exposure, -4, 4) && within(look.contrast, 0, 3) && within(look.warmth, -1, 1) &&
                within(look.saturation, 0, 3) && within(look.midtones, -1, 1) &&
                look.blend >= Blend::Normal && look.blend <= Blend::Multiply,
            "Invalid color or blend setting.");
    const auto& tones = look.tones;
    for (double value : {tones.shadows, tones.highlights, tones.tint, tones.blacks, tones.whites})
        require(within(value, -1, 1), "Invalid advanced color setting.");
    require(look.graphic.title.size() <= 320 && look.graphic.logoPng.size() <= 256 * 1024,
            "Choose a shorter title or smaller logo.");
    const auto& graphic = look.graphic;
    require(within(graphic.animation, 0, 4) && within(graphic.edge, 1, 240) &&
                within(graphic.palette, 0, 3) && within(graphic.size, 50, 180),
            "Invalid graphic style.");
    fades(look.fadeIn, look.fadeOut, length);
    int last = -1;
    require(look.motion.size() <= 2048, "Too many keyframes on one clip.");
    for (auto m : look.motion) {
        require(m.frame > last && m.frame < length && within(m.x, -1, 2) && within(m.y, -1, 2) &&
                    within(m.scale, .05, 5) && within(m.opacity, 0, 1),
                "Invalid position, scale or opacity keyframe.");
        last = m.frame;
    }
}
void validatePart(const Part& p, int lanes, int available, Rate rate) {
    require(p.lane >= 0 && p.lane < lanes, "Choose an available lane.");
    require(p.range.first >= 0 && p.range.end <= available && p.range.end > p.range.first,
            "Keep at least one frame inside the source bounds.");
    require(p.at >= 0 && p.at < maxFrames && p.end() <= maxFrames &&
                rate.sampleAt(p.end()) <= Sample(maxProgramSeconds) * sampleRate,
            "Keep the timeline within 36 minutes and after its start.");
}
void validateClip(const Clip& c, Rate rate) {
    require(!c.source.id.empty() && c.source.frames > 0 && c.source.frames <= maxFrames,
            "Invalid source.");
    require(!c.id.empty() && c.id.size() <= 384 && c.label.size() <= 1024 && (c.picture || c.sound),
            "Invalid clip.");
    require(c.speed >= minSpeed && c.speed <= maxSpeed, "Choose a speed from 25% to 400%.");
    if (c.soundSource) {
        require(c.picture && c.sound, "A separate sound source requires linked picture and sound.");
        require(!c.soundSource->id.empty() && c.soundSource->frames > 0 &&
                    c.soundSource->frames <= maxFrames,
                "Invalid sound source.");
    }
    if (c.soundSpeed != 0) {
        require(c.picture && c.sound, "A separate sound speed requires linked picture and sound.");
        require(c.soundSpeed >= minSpeed && c.soundSpeed <= maxSpeed,
                "Choose a sound speed from 25% to 400%.");
    }
    require(c.dissolve >= 0 && c.dissolve <= (c.picture ? c.picture->range.size() : 0),
            "Choose a dissolve no longer than its clip.");
    const int count = c.available(rate);
    if (c.picture) {
        require(!c.source.audioOnly, "A sound cannot occupy a picture lane.");
        validatePart(*c.picture, videoTracks, count, rate);
        validateLook(c.look, c.picture->range.size());
    }
    if (c.sound) {
        require(c.audioSource().hasAudio, "No audio stream is available.");
        validatePart(*c.sound, audioTracks, c.audioAvailable(rate), rate);
        validateMix(c.mix.gain, c.mix.pan);
        for (double db : c.mix.eq)
            require(within(db, -12, 12), "Choose an EQ level between -12 and +12 dB.");
        int last = -1;
        require(c.mix.volume.size() <= 2048, "Too many volume keyframes.");
        for (auto key : c.mix.volume) {
            require(key.frame > last && key.frame <= c.sound->range.size() && within(key.gain, 0, 4),
                    "Invalid volume keyframe.");
            last = key.frame;
        }
        fades(c.mix.fadeIn, c.mix.fadeOut, c.sound->range.size());
        require(c.mix.crossfade >= 0 && c.mix.crossfade <= c.sound->range.size(),
                "Choose a crossfade no longer than its clip.");
    }
}
void validateFrame(Frame frame) {
    const auto [w, h, fill] = frame;
    const bool automatic = w == 0 && h == 0;
    require(automatic || (w > 0 && h > 0 && w <= 100 && h <= 100 && w <= 3 * h && h <= 3 * w),
            "Choose a frame shape between 1:3 and 3:1.");
}
using Intervals = std::array<std::vector<Span>, videoTracks + audioTracks>;
void checkCollisions(Intervals& lanes) {
    for (auto& ranges : lanes) {
        std::ranges::sort(ranges, {}, &Span::first);
        int previous = 0;
        for (auto r : ranges) {
            require(r.first >= previous, "Clips would overlap. Use another lane or overwrite.");
            previous = r.end;
        }
    }
}
bool direct(const Sequence& seq, const Clip& c) {
    if (seq.limiter || !seq.layers.empty() || !c.picture || c.picture->at != 0 ||
        c.source.rate != seq.rate || c.look != Look{} || c.speed != 100 || c.soundSource.has_value() ||
        c.soundSpeed != 0 || c.mix.crossfade != 0 || seq.frame != Frame{} || seq.captions.on ||
        !seq.visible(c.picture->lane) || c.source.hasAudio != bool(c.sound))
        return false;
    if (!c.sound)
        return true;
    const auto& mix = seq.audio.at(c.sound->lane);
    return c.sound->at == 0 && c.sound->range == c.picture->range && c.mix == Mix{} && mix.gain == 1 &&
           mix.pan == 0 && seq.audible(c.sound->lane);
}
void validateLayer(const GraphicLayer& l) {
    const bool scene = l.kind == GraphicLayer::Scene;
    require(l.track >= 0 && l.track < graphicTracks, "Only real tracks can hold a graphic.");
    require(l.span.first >= 0 && l.span.end <= maxFrames && l.span.end > l.span.first &&
                l.skip >= 0 && l.rest >= 0 && l.skip <= maxFrames && l.rest <= maxFrames &&
                l.kind >= GraphicLayer::Text && l.kind <= GraphicLayer::Scene && l.rgb <= 0xffffff &&
                l.edge >= 0 && l.edge <= maxFrames && within(l.easeIn, 0, 1) &&
                within(l.easeOut, l.easeIn, 1) && within(l.travel, -1, 1),
            "Check the graphic range, anchor and easing.");
    // A scene can start outside the frame and be larger than it.
    require(scene ? within(l.x, -2, 3) && within(l.y, -2, 3) && within(l.width, .05, 5)
                  : within(l.x, 0, 1) && within(l.y, 0, 1) && within(l.width, .01, 1) &&
                        within(l.height, .01, 1),
            "Check the graphic range, anchor and easing.");
    require(l.kind == GraphicLayer::Box ||
                (!l.content.empty() && l.content.size() <= (l.kind == GraphicLayer::Text ? 4096 : 262144)),
            "Choose a title or logo.");
}
} // namespace

namespace {
bool validLabel(const std::string& name, int color, size_t bytes) {
    return name.size() <= bytes && color >= 0 && color <= 6 &&
           std::ranges::none_of(name, [](unsigned char c) { return c < 32 || c == 127; });
}
void validateTrack(const Track& track) {
    validateMix(track.gain, track.pan);
    require(within(track.duck, 0, 1), "Choose a valid volume for ducking.");
    require(validLabel(track.name, track.color, 160),
            "Choose a short track name and an available color.");
}
} // namespace
void validateSequence(const Sequence& seq) {
    require(!seq.id.empty() && seq.id.size() <= 384 && seq.revision >= 0 &&
                seq.revision < std::numeric_limits<Revision>::max(),
            "Invalid sequence revision.");
    require(seq.clips.size() <= maxClips && seq.markers.size() <= maxClips,
            "Too many clips or markers.");
    for (const auto& t : seq.audio)
        validateTrack(t);
    for (const auto& t : seq.video)
        validateTrack(t);
    validateFrame(seq.frame);
    require(seq.layers.size() <= maxLayers, "Too many graphics.");
    std::set<Id> names;
    for (const auto& l : seq.layers) {
        require(!l.id.empty() && l.id.size() <= 128 && names.insert(l.id).second,
                "One name per graphic is needed.");
        validateLayer(l);
    }
    require(seq.captions.place >= CaptionPlace::Bottom && seq.captions.place <= CaptionPlace::Top &&
                seq.captions.size >= 50 && seq.captions.size <= 200,
            "Choose a caption size from 50% to 200%.");
    std::set<Id> seen;
    Intervals ranges;
    for (const auto& clip : seq.clips) {
        validateClip(clip, seq.rate);
        require(seen.insert(clip.id).second, "A clip ID was already used.");
        if (clip.picture)
            ranges[clip.picture->lane].push_back({clip.picture->at, clip.picture->end()});
        if (clip.sound)
            ranges[videoTracks + clip.sound->lane].push_back({clip.sound->at, clip.sound->end()});
    }
    checkCollisions(ranges);
    int last = -1;
    for (int frame : seq.markers) {
        require(frame > last && frame <= maxFrames, "Invalid marker position.");
        last = frame;
    }
    for (const auto& [frame, note] : seq.markerNotes)
        require(std::ranges::binary_search(seq.markers, frame) &&
                    validLabel(note.name, note.color, 320) && note != MarkerNote{},
                "Invalid marker label.");
}
Plan compile(const Sequence& seq, bool composite) {
    validateSequence(seq);
    require(!seq.clips.empty(), "Add a clip to the timeline first.");
    const auto& first = seq.clips.front();
    if (!composite && seq.clips.size() == 1 && direct(seq, first))
        return {seq.id, seq.revision, first.source, first.picture->range};
    const auto length = seq.length();
    return {seq.id, seq.revision, Source{seq.id, seq.rate, length, seq.hasAudio()}, Span{0, length},
            true};
}
namespace {
std::pair<const Clip*, const Clip*> findSeam(const Sequence& seq, const Clip* target, bool audio) {
    if (!target)
        return {nullptr, nullptr};
    if (const auto* prev = audio ? seq.audioBefore(*target) : seq.before(*target))
        return {prev, target};
    if (const auto* next = audio ? seq.audioAfter(*target) : seq.after(*target))
        return {target, next};
    return {nullptr, nullptr};
}
int minPartLen(const Clip& c) {
    int m = maxFrames;
    if (c.picture)
        m = std::min(m, c.picture->range.size());
    if (c.sound)
        m = std::min(m, c.sound->range.size());
    return m == maxFrames ? 0 : m;
}
int prevIncomingPost(const Sequence& seq, const Clip& prev, bool wantVideo, bool wantAudio) {
    int keep = 0;
    if (wantVideo && prev.picture && prev.dissolve > 0)
        keep = std::max(keep, pictureTransitionSpan(seq, prev).post);
    if (wantAudio && prev.sound && prev.mix.crossfade > 0) {
        const auto s = audioTransitionSpan(seq, prev);
        if (s.overlap)
            keep = std::max(keep, s.post);
    }
    return keep;
}
bool laneLocked(const Sequence& seq, const Clip& c, bool video, bool audio) {
    if (video && c.picture && seq.video[c.picture->lane].locked)
        return true;
    if (audio && c.sound && seq.audio[c.sound->lane].locked)
        return true;
    return false;
}
bool appendLaneLocalTrim(const Sequence& seq, const Clip& prev, const Clip& next, int needA, int needB,
                         bool video, bool audio, Edits& out) {
    const int shift = needA + needB;
    if (shift <= 0)
        return true;
    const int oldCut = video && next.picture ? next.picture->at : next.sound->at;
    auto pushTrim = [&](const Clip& c, int headCut, int tailCut) {
        if (video && c.picture) {
            Part p = *c.picture;
            p.range.first += headCut;
            p.range.end -= tailCut;
            if (c.id == next.id)
                p.at -= needA;
            out.emplace_back(PictureRange{c.id, p});
        }
        if (audio && c.sound) {
            Part p = *c.sound;
            p.range.first += headCut;
            p.range.end -= tailCut;
            if (c.id == next.id)
                p.at -= needA;
            out.emplace_back(SoundRange{c.id, p});
        }
    };
    if (needA > 0)
        pushTrim(prev, 0, needA);
    if (needB > 0)
        pushTrim(next, needB, 0);
    else if (needA > 0)
        pushTrim(next, 0, 0);
    std::vector<const Clip*> followers;
    for (const auto& c : seq.clips) {
        if (c.id == prev.id || c.id == next.id)
            continue;
        bool onVideo = video && prev.picture && c.picture && c.picture->lane == prev.picture->lane &&
                       c.picture->at >= oldCut;
        bool onAudio = audio && prev.sound && c.sound && c.sound->lane == prev.sound->lane &&
                       c.sound->at >= oldCut;
        if (onVideo || onAudio)
            followers.push_back(&c);
    }
    std::ranges::sort(followers, [&](const Clip* a, const Clip* b) {
        const int atA = video && a->picture ? a->picture->at : a->sound->at;
        const int atB = video && b->picture ? b->picture->at : b->sound->at;
        return atA < atB;
    });
    for (const auto* f : followers) {
        if (laneLocked(seq, *f, video && prev.picture && f->picture && f->picture->lane == prev.picture->lane,
                       audio && prev.sound && f->sound && f->sound->lane == prev.sound->lane))
            return false;
        if (video && prev.picture && f->picture && f->picture->lane == prev.picture->lane) {
            Part p = *f->picture;
            p.at -= shift;
            out.emplace_back(PictureRange{f->id, p});
        }
        if (audio && prev.sound && f->sound && f->sound->lane == prev.sound->lane) {
            Part p = *f->sound;
            p.at -= shift;
            out.emplace_back(SoundRange{f->id, p});
        }
    }
    return true;
}
int appendTransitionEdits(Edits& edits, const Clip* nextV, const Clip* nextA, bool wantVideo,
                          bool wantAudio, int d, int needB) {
    int applied = 0;
    if (wantVideo && nextV) {
        const int maxV = std::max(1, nextV->picture->range.size() - needB);
        const int vd = std::clamp(d, 0, maxV);
        applied = std::max(applied, vd);
        if (vd != nextV->dissolve)
            edits.emplace_back(Dissolve{nextV->id, vd});
    }
    if (wantAudio && nextA) {
        const int maxA = std::max(1, nextA->sound->range.size() - needB);
        const int ad = std::clamp(d, 0, maxA);
        applied = std::max(applied, ad);
        auto mix = nextA->mix;
        mix.crossfade = ad;
        if (mix != nextA->mix)
            edits.emplace_back(AdjustSound{nextA->id, mix});
    }
    return applied;
}
bool canApplyEdits(const Sequence& seq, const Edits& edits) {
    try {
        (void)applyEdits(seq, edits);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}
std::string trimNotice(Rate rate, int trimmed) {
    const double secs = double(trimmed) / std::max(1.0, rate.fps());
    std::ostringstream out;
    out << "Transition added · trimmed " << std::fixed << std::setprecision(secs < 1.0 ? 2 : 1) << secs
        << " s for overlap handles";
    return out.str();
}
} // namespace
TransitionPlan planTransition(const Sequence& seq, const Id& videoClipId, const Id& audioClipId,
                              bool wantVideo, bool wantAudio, int requestedFrames) {
    TransitionPlan plan;
    const Clip* videoTarget = videoClipId.empty() ? nullptr : seq.find(videoClipId);
    const Clip* audioTarget = audioClipId.empty() ? nullptr : seq.find(audioClipId);
    if (requestedFrames <= 0) {
        if (wantVideo && videoTarget) {
            const auto [prevV, nextV] = findSeam(seq, videoTarget, false);
            const Clip* clr = (videoTarget->dissolve > 0) ? videoTarget : nextV;
            if (clr && clr->dissolve != 0)
                plan.edits.emplace_back(Dissolve{clr->id, 0});
            (void)prevV;
        }
        if (wantAudio && audioTarget) {
            const auto [prevA, nextA] = findSeam(seq, audioTarget, true);
            const Clip* clr = (audioTarget->mix.crossfade > 0) ? audioTarget : nextA;
            if (clr && clr->mix.crossfade != 0) {
                auto mix = clr->mix;
                mix.crossfade = 0;
                plan.edits.emplace_back(AdjustSound{clr->id, mix});
            }
            (void)prevA;
        }
        plan.ok = true;
        return plan;
    }
    const auto [prevV, nextV] =
        wantVideo ? findSeam(seq, videoTarget, false) : std::pair<const Clip*, const Clip*>{nullptr, nullptr};
    const auto [prevA, nextA] =
        wantAudio ? findSeam(seq, audioTarget, true) : std::pair<const Clip*, const Clip*>{nullptr, nullptr};
    const bool hasV = prevV && nextV;
    const bool hasA = prevA && nextA;
    if (!hasV && !hasA) {
        plan.error = wantVideo ? "Place this clip right next to another to dissolve between them."
                               : "Place this clip right next to another to crossfade audio.";
        return plan;
    }
    const bool samePair = (!hasV || !hasA) || (prevV->id == prevA->id && nextV->id == nextA->id);
    if (!samePair) {
        const auto planV = planTransition(seq, nextV->id, {}, true, false, requestedFrames);
        if (planV.ok) {
            plan.edits.insert(plan.edits.end(), planV.edits.begin(), planV.edits.end());
            plan.appliedFrames = std::max(plan.appliedFrames, planV.appliedFrames);
            plan.trimmedFrames += planV.trimmedFrames;
        }
        Sequence afterV = planV.ok && !planV.edits.empty() ? applyEdits(seq, planV.edits) : seq;
        const auto planA = planTransition(afterV, {}, nextA->id, false, true, requestedFrames);
        if (planA.ok) {
            plan.edits.insert(plan.edits.end(), planA.edits.begin(), planA.edits.end());
            plan.appliedFrames = std::max(plan.appliedFrames, planA.appliedFrames);
            plan.trimmedFrames += planA.trimmedFrames;
        }
        if (!planV.ok && !planA.ok) {
            plan.error = !planV.error.empty() ? planV.error : planA.error;
            return plan;
        }
        plan.notice = !planA.notice.empty() ? planA.notice : planV.notice;
        plan.ok = true;
        return plan;
    }
    const Clip& prev = hasV ? *prevV : *prevA;
    const Clip& next = hasV ? *nextV : *nextA;
    const bool linkedBoth = prev.picture && prev.sound && next.picture && next.sound;
    const bool trimVideo = hasV || linkedBoth;
    const bool trimAudio = hasA || linkedBoth;
    const bool useBothHandles = hasV && hasA;

    if (hasV && laneLocked(seq, prev, true, false)) {
        plan.error = "Unlock the video track to add a dissolve.";
        return plan;
    }
    if (hasA && !hasV && linkedBoth && laneLocked(seq, prev, true, false)) {
        const int butt = std::min({requestedFrames, prev.sound->range.size(), next.sound->range.size()});
        auto mix = next.mix;
        mix.crossfade = butt;
        if (mix != next.mix)
            plan.edits.emplace_back(AdjustSound{next.id, mix});
        plan.appliedFrames = butt;
        plan.notice = "Added audio crossfade at cut (video track locked)";
        plan.ok = true;
        return plan;
    }
    if (hasA && laneLocked(seq, prev, false, true)) {
        plan.error = "Unlock the audio track to add a crossfade.";
        return plan;
    }

    int spareOut = maxFrames;
    int spareIn = maxFrames;
    if (trimVideo && prev.picture && next.picture) {
        spareOut = std::min(spareOut, prev.available(seq.rate) - prev.picture->range.end);
        spareIn = std::min(spareIn, next.picture->range.first);
    }
    if (trimAudio && prev.sound && next.sound) {
        spareOut = std::min(spareOut, prev.audioAvailable(seq.rate) - prev.sound->range.end);
        spareIn = std::min(spareIn, next.sound->range.first);
    }
    const int prevMin = minPartLen(prev);
    const int nextMin = minPartLen(next);
    const int prevLeftKeep = prevIncomingPost(seq, prev, hasV || useBothHandles, hasA || useBothHandles);

    int bestD = 0, bestNeedA = 0, bestNeedB = 0;
    for (int d = requestedFrames; d >= 1; --d) {
        const int pre = d / 2;
        const int post = d - pre;
        const int needA = std::max(0, post - spareOut);
        const int needB = std::max(0, pre - spareIn);
        const int prevLeft = prevMin - needA;
        const int nextLeft = nextMin - needB;
        if (prevLeft >= std::max(1, prevLeftKeep + pre) && nextLeft >= std::max(1, d)) {
            bestD = d;
            bestNeedA = needA;
            bestNeedB = needB;
            break;
        }
    }
    if (bestD <= 0) {
        if (!hasV && hasA) {
            const int butt = std::min({requestedFrames, prev.sound->range.size(), next.sound->range.size()});
            auto mix = next.mix;
            mix.crossfade = butt;
            if (mix != next.mix)
                plan.edits.emplace_back(AdjustSound{next.id, mix});
            plan.appliedFrames = butt;
            plan.notice = "Added audio crossfade at cut";
            plan.ok = true;
            return plan;
        }
        plan.error = "These clips are too short to overlap here.";
        return plan;
    }

    if (bestNeedA > 0 || bestNeedB > 0) {
        const bool audioOnly = !prev.picture && !next.picture;
        const bool overlayVideoOnly = !prev.sound && !next.sound && prev.picture && prev.picture->lane > 0;
        Edits trimEdits;
        bool trimmed = false;
        if (!audioOnly && !overlayVideoOnly) {
            Edits rippleTry;
            const auto pLead = prev.lead();
            const auto nLead = next.lead();
            if (bestNeedA > 0)
                rippleTry.emplace_back(Trim{prev.id, {pLead.range.first, pLead.range.end - bestNeedA}, true});
            if (bestNeedB > 0)
                rippleTry.emplace_back(Trim{next.id, {nLead.range.first + bestNeedB, nLead.range.end}, true});
            const int applied =
                appendTransitionEdits(rippleTry, hasV ? nextV : nullptr, hasA ? nextA : nullptr, hasV, hasA,
                                      bestD, bestNeedB);
            if (canApplyEdits(seq, rippleTry)) {
                plan.edits = std::move(rippleTry);
                plan.appliedFrames = applied;
                plan.trimmedFrames = bestNeedA + bestNeedB;
                plan.notice = trimNotice(seq.rate, plan.trimmedFrames);
                plan.ok = true;
                return plan;
            }
        }
        trimmed = appendLaneLocalTrim(seq, prev, next, bestNeedA, bestNeedB, trimVideo, trimAudio, trimEdits);
        if (trimmed) {
            const int applied =
                appendTransitionEdits(trimEdits, hasV ? nextV : nullptr, hasA ? nextA : nullptr, hasV, hasA,
                                      bestD, bestNeedB);
            if (canApplyEdits(seq, trimEdits)) {
                plan.edits = std::move(trimEdits);
                plan.appliedFrames = applied;
                plan.trimmedFrames = bestNeedA + bestNeedB;
                plan.notice = trimNotice(seq.rate, plan.trimmedFrames);
                plan.ok = true;
                return plan;
            }
        }
        if (!hasV && hasA) {
            const int butt = std::min({requestedFrames, prev.sound->range.size(), next.sound->range.size()});
            auto mix = next.mix;
            mix.crossfade = butt;
            if (mix != next.mix)
                plan.edits.emplace_back(AdjustSound{next.id, mix});
            plan.appliedFrames = butt;
            plan.notice = "Added audio crossfade at cut";
            plan.ok = true;
            return plan;
        }
        plan.error = "Could not trim clips for overlap. Check for locked tracks.";
        return plan;
    }

    plan.appliedFrames = appendTransitionEdits(plan.edits, hasV ? nextV : nullptr, hasA ? nextA : nullptr,
                                               hasV, hasA, bestD, 0);
    plan.ok = true;
    return plan;
}
} // namespace aureon

#include "PrecisionTrim.hpp"
#include <algorithm>
#include <stdexcept>

namespace aureon {
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::invalid_argument(message);
}

// How the three numbers of a Part answer to one frame of delta.
struct Travel {
    int first = 0, end = 0, at = 0;
    int head() const { return at; }
    int tail() const { return at + end - first; }
    int size() const { return end - first; }
    bool operator==(const Travel&) const = default;
};
constexpr Travel slipped{1, 1, 0}, carried{0, 0, 1}, headCut{1, 0, 1}, tailCut{0, 1, 0};

struct Change {
    const Clip* clip;
    Travel picture = {}, sound = {};
};
using Changes = std::vector<Change>;

const std::optional<Part>& partOf(const Clip& clip, Lane type) {
    return type == Lane::Video ? clip.picture : clip.sound;
}
Travel travelOf(const Changes& changes, const Clip& clip, Lane type) {
    for (const auto& change : changes)
        if (change.clip == &clip)
            return type == Lane::Video ? change.picture : change.sound;
    return {};
}
Part moved(Part part, Travel travel, int delta) {
    part.range.first += travel.first * delta;
    part.range.end += travel.end * delta;
    part.at += travel.at * delta;
    return part;
}

// The deltas that keep every promise, with the promise that ends each side.
class Limits {
  public:
    // Keeps spare + slope * delta at zero or more.
    void keep(int slope, int spare, const char* reason) {
        if (slope > 0 && -spare > range.minimum)
            range.minimum = -spare, earlier = reason;
        if (slope < 0 && spare < range.maximum)
            range.maximum = spare, later = reason;
    }
    void freeze(int slope, const char* reason) {
        keep(slope, 0, reason);
        keep(-slope, 0, reason);
    }
    void check(int delta, TrimMode mode) const {
        const bool late = delta > 0;
        const int most = late ? range.maximum : -range.minimum;
        if (delta >= range.minimum && delta <= range.maximum)
            return;
        std::string text = mode == TrimMode::Slip    ? "This clip can slip "
                           : mode == TrimMode::Slide ? "This clip can slide "
                                                     : "This cut can move ";
        text +=
            most ? "at most " + std::to_string(most) + (most == 1 ? " frame" : " frames") : "no frames";
        throw std::invalid_argument(text + (late ? " later. " : " earlier. ") +
                                    (late ? later : earlier));
    }
    TrimRange range{-maxFrames, maxFrames};

  private:
    const char* earlier = "";
    const char* later = "";
};

bool touches(const Clip& left, const Clip& right) {
    return left.sound && right.sound && left.sound->lane == right.sound->lane &&
           left.sound->end() == right.sound->at;
}
// Moves the end of left and the start of right, carrying what lies between them.
Changes moveCut(const Clip& left, const Clip& right, const Clip* between) {
    Change a{&left}, b{&right};
    if (between ? !between->picture : !left.picture || !right.picture) {
        a.sound = tailCut;
        b.sound = headCut;
    } else {
        a.picture = tailCut;
        b.picture = headCut;
        // Linked sound follows an edge it is aligned with. A split edge stays where it was put,
        // unless it meets sound that moves.
        bool tail = left.sound &&
                    (left.sound->end() == left.picture->end() || (between && touches(left, *between)));
        bool head = right.sound &&
                    (right.sound->at == right.picture->at || (between && touches(*between, right)));
        if (touches(left, right))
            tail = head = tail || head;
        if (tail)
            a.sound = tailCut;
        if (head)
            b.sound = headCut;
    }
    if (!between)
        return {a, b};
    return {a, {between, between->picture ? carried : Travel{}, between->sound ? carried : Travel{}}, b};
}
Changes changesFor(const Sequence& seq, const Clip& clip, TrimMode mode) {
    require(mode >= TrimMode::Slip && mode <= TrimMode::RollOut, "Choose a trim mode.");
    if (mode == TrimMode::Slip) {
        require(!clip.picture || !clip.sound || clip.speed == clip.effectiveAudioSpeed(),
                "The linked sound plays at a different speed from its picture, so a slip would lose "
                "their sync. Separate the audio first.");
        return {{&clip, clip.picture ? slipped : Travel{}, clip.sound ? slipped : Travel{}}};
    }
    const auto* before = clip.picture ? seq.before(clip) : seq.audioBefore(clip);
    const auto* after = clip.picture ? seq.after(clip) : seq.audioAfter(clip);
    require(mode == TrimMode::RollOut || before,
            "Nothing touches the start of this clip. Place another clip right before it.");
    require(mode == TrimMode::RollIn || after,
            "Nothing touches the end of this clip. Place another clip right after it.");
    if (mode == TrimMode::Slide)
        return moveCut(*before, *after, &clip);
    return mode == TrimMode::RollIn ? moveCut(*before, clip, nullptr) : moveCut(clip, *after, nullptr);
}

bool locked(const Sequence& seq, const Clip& clip, Lane type) {
    const auto& part = partOf(clip, type);
    return part && (type == Lane::Video ? seq.video[part->lane].locked : seq.audio[part->lane].locked);
}
void checkLocks(const Sequence& seq, const Clip& selected, const Changes& changes) {
    for (auto type : {Lane::Video, Lane::Audio}) {
        require(!locked(seq, selected, type), "A linked track is locked. Unlock it to edit this clip.");
        for (const auto& change : changes)
            require(travelOf(changes, *change.clip, type) == Travel{} ||
                        !locked(seq, *change.clip, type),
                    "The neighboring clip is on a locked track. Unlock it to move this cut.");
    }
}

// What a transition on screen or in the sound takes from the two clips it joins.
struct Join {
    const Clip *from, *to;
    int asked; // The length that was chosen. Short handles can leave the span below it.
    AudioJoinSpan span;
};
// The clip that a transition asked for on this one starts from.
const Clip* joinedFrom(const Sequence& seq, const Clip& to, Lane type) {
    if (type == Lane::Audio && to.mix.crossfade > 0)
        return seq.audioBefore(to);
    const auto* from = to.dissolve > 0 ? seq.before(to) : nullptr;
    if (type == Lane::Video || !from)
        return from;
    // Linked sound shares a dissolve only when it is cut together with the picture.
    const bool together = to.sound && from->sound && to.sound->at == to.picture->at &&
                          from->sound->end() == from->picture->end();
    return together ? from : nullptr;
}
std::vector<Join> joinsAround(const Sequence& seq, const Clip& clip, Lane type) {
    std::vector<Join> joins;
    const auto add = [&](const Clip* to) {
        const auto* from = to ? joinedFrom(seq, *to, type) : nullptr;
        if (!from || (from != &clip && to != &clip))
            return;
        if (type == Lane::Audio) {
            const int asked = to->mix.crossfade > 0 ? to->mix.crossfade : to->dissolve;
            joins.push_back({from, to, asked, audioTransitionSpan(seq, *to)});
        } else {
            const auto span = pictureTransitionSpan(seq, *to);
            joins.push_back({from, to, to->dissolve, {span.pre, span.post, true}});
        }
    };
    add(&clip);
    const auto* next = seq.after(clip);
    add(next);
    if (type == Lane::Audio && seq.audioAfter(clip) != next)
        add(seq.audioAfter(clip));
    return joins;
}

// A sound join with spare source on only one side leans that way. More spare sound after the outgoing
// clip lets it lean further into the incoming one, where the next join may need the room.
int leanRoom(const Sequence& seq, const Join& join) {
    const auto& sound = *join.to->sound;
    int next = 0;
    for (const auto& other : joinsAround(seq, *join.to, Lane::Audio))
        if (other.from == join.to)
            next = std::max(next, other.span.pre);
    const int room = sound.range.size() - next;
    const int furthest = join.asked - std::min(join.asked / 2, sound.range.first);
    return room < furthest ? room : maxFrames;
}

constexpr auto sourceEnds = "The source has no more frames there.";
constexpr auto transitionNeeds = "A transition uses the source frames that are left. Shorten it first.";
constexpr auto crossfadeStays = "The sound crossfade beside this clip would break. Remove it first.";
constexpr auto tooShort = "A clip would be too short for its fades and transitions.";
constexpr auto oneFrame = "Each clip keeps at least one frame.";

void limitSource(Limits& limits, const Sequence& seq, const Clip& clip, Lane type, Travel travel) {
    const bool video = type == Lane::Video;
    const auto& part = *partOf(clip, type);
    const int head = part.range.first;
    const int tail = (video ? clip.available(seq.rate) : clip.audioAvailable(seq.rate)) - part.range.end;
    int usedHead = 0, usedTail = 0, own = 0, next = 0;
    for (const auto& join : joinsAround(seq, clip, type)) {
        const auto& span = join.span;
        const bool incoming = join.to == &clip;
        (incoming ? own : next) = std::max(incoming ? own : next, incoming ? span.post : span.pre);
        // Without spare sound the crossfade dips through the cut. Any handle would turn it into
        // an overlap of only that many frames.
        if (span.total() > 0 && !span.overlap)
            limits.freeze(incoming ? travel.first : travel.end, crossfadeStays);
        else if (incoming)
            usedHead = std::max(span.pre, std::min(join.asked / 2, head));
        else {
            usedTail = std::max(usedTail, span.post);
            if (!video)
                limits.keep(travel.end, std::max(0, leanRoom(seq, join) - tail), transitionNeeds);
        }
    }
    // A transition can already run past the end of its source. It must not get worse.
    limits.keep(travel.first, head - usedHead, usedHead ? transitionNeeds : sourceEnds);
    limits.keep(-travel.end, std::max(0, tail - usedTail), usedTail ? transitionNeeds : sourceEnds);
    const int fades = video ? clip.look.fadeIn + clip.look.fadeOut : clip.mix.fadeIn + clip.mix.fadeOut;
    const int shortest = std::max({1, fades, video ? clip.dissolve : clip.mix.crossfade, own + next});
    limits.keep(travel.size(), std::max(0, part.range.size() - shortest),
                shortest > 1 ? tooShort : oneFrame);
}
void limitPlace(Limits& limits, const Sequence& seq, const Changes& changes, const Clip& clip,
                Lane type) {
    const auto& part = *partOf(clip, type);
    const auto travel = travelOf(changes, clip, type);
    const int last = seq.rate.frameAt(Sample(maxProgramSeconds) * sampleRate);
    limits.keep(travel.head(), part.at, "The timeline starts there.");
    limits.keep(-travel.tail(), last - part.end(), "The timeline ends there, at 36 minutes.");
    for (const auto& join : joinsAround(seq, clip, type))
        if (join.span.total() > 0)
            limits.freeze(travelOf(changes, *join.to, type).head() -
                              travelOf(changes, *join.from, type).tail(),
                          crossfadeStays);
    for (const auto& other : seq.clips) {
        const auto& beside = partOf(other, type);
        if (&other == &clip || !beside || beside->lane != part.lane)
            continue;
        const auto away = travelOf(changes, other, type);
        if (beside->at >= part.end())
            limits.keep(away.head() - travel.tail(), beside->at - part.end(),
                        "Another clip is in the way on its track.");
        else
            limits.keep(travel.head() - away.tail(), part.at - beside->end(),
                        "Another clip is in the way on its track.");
    }
}

struct TrimPlan {
    Changes changes; // In timeline order.
    Limits limits;
};
TrimPlan planTrim(const Sequence& seq, const Id& id, TrimMode mode) {
    validateSequence(seq);
    const auto& clip = seq.get(id);
    TrimPlan plan{changesFor(seq, clip, mode), {}};
    checkLocks(seq, clip, plan.changes);
    for (const auto& change : plan.changes)
        for (auto type : {Lane::Video, Lane::Audio})
            if (const auto travel = travelOf(plan.changes, *change.clip, type); travel != Travel{}) {
                limitSource(plan.limits, seq, *change.clip, type, travel);
                limitPlace(plan.limits, seq, plan.changes, *change.clip, type);
            }
    return plan;
}
void append(Edits& edits, const Change& change, int delta) {
    const auto& clip = *change.clip;
    if (change.picture == carried || change.sound == carried) {
        edits.emplace_back(Move{clip.id, clip.lead().at + delta, clip.picture ? clip.picture->lane : 0,
                                clip.sound ? clip.sound->lane : 0});
        return;
    }
    if (change.picture == slipped || change.sound == slipped) {
        // A range edit would carry the keyframes along with the source and drop those that leave.
        auto value = clip;
        if (value.picture)
            value.picture = moved(*value.picture, slipped, delta);
        if (value.sound)
            value.sound = moved(*value.sound, slipped, delta);
        edits.emplace_back(Replace{std::move(value)});
        return;
    }
    if (change.picture != Travel{})
        edits.emplace_back(PictureRange{clip.id, moved(*clip.picture, change.picture, delta)});
    if (change.sound != Travel{})
        edits.emplace_back(SoundRange{clip.id, moved(*clip.sound, change.sound, delta)});
}
} // namespace

TrimRange trimLimits(const Sequence& seq, const Id& id, TrimMode mode) {
    return planTrim(seq, id, mode).limits.range;
}
Edits precisionTrim(const Sequence& seq, const Id& id, TrimMode mode, int delta) {
    auto [changes, limits] = planTrim(seq, id, mode);
    require(delta != 0, "Trim by at least one frame.");
    limits.check(delta, mode);
    // The clip that gives way goes first, because every step has to be a valid cut.
    if (delta > 0)
        std::ranges::reverse(changes);
    Edits edits;
    for (const auto& change : changes)
        append(edits, change, delta);
    (void)applyEdits(seq, edits);
    return edits;
}
} // namespace aureon

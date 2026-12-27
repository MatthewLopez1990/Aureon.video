#include "Film.hpp"
#include "Studio.hpp"
#include "media/Graphics.hpp"
#include <QFileInfo>
#include <QJsonObject>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace aureon::desktop {
namespace {
QString str(const std::string& value) {
    return QString::fromStdString(value);
}
QString label(const ProjectView& view, const Clip& clip) {
    return str(clip.label.empty() ? view.library.at(clip.source.id).name : clip.label);
}
// Show picture, then sound, in first-use order. Keep unused originals at the end by name.
std::vector<const MediaFile*> binOrder(const ProjectView& view) {
    using Position = std::tuple<int, int, int>;
    std::map<Id, Position> first;
    const auto add = [&](const Id& id, const Part& part, int kind) {
        const Position here{kind, part.at, part.lane};
        auto [pos, added] = first.emplace(id, here);
        if (!added)
            pos->second = std::min(pos->second, here);
    };
    for (const auto& clip : view.sequence.clips) {
        if (clip.picture)
            add(clip.source.id, *clip.picture, 0);
        if (clip.sound)
            add(clip.audioSource().id, *clip.sound, 1);
    }
    std::vector<const MediaFile*> rows;
    for (const auto& [id, source] : view.library) {
        first.try_emplace(id, 2, 0, 0);
        rows.push_back(&source);
    }
    std::stable_sort(rows.begin(), rows.end(), [&](const auto* a, const auto* b) {
        const auto& x = first.at(a->source.id);
        const auto& y = first.at(b->source.id);
        return x != y ? x < y : a->name < b->name;
    });
    return rows;
}
QVariantMap details(const Clip& c) {
    QVariantList volume;
    for (auto k : c.mix.volume)
        volume.append(QVariantMap{{"frame", k.frame}, {"gain", k.gain}});
    QVariantList keys;
    for (auto k : c.look.motion)
        keys.append(QVariantMap{
            {"frame", k.frame}, {"x", k.x}, {"y", k.y}, {"scale", k.scale}, {"opacity", k.opacity}});
    return {{"id", str(c.id)},
            {"source", str(c.source.id)},
            {"picture", bool(c.picture)},
            {"sound", bool(c.sound)},
            {"at", c.lead().at},
            {"frames", c.lead().range.size()},
            {"videoLane", c.picture ? c.picture->lane : -1},
            {"audioLane", c.sound ? c.sound->lane : -1},
            {"soundAt", c.sound ? c.sound->at : 0},
            {"soundFirst", c.sound ? c.sound->range.first : 0},
            {"soundEnd", c.sound ? c.sound->range.end : 0},
            {"volumeKeys", volume},
            {"bypass", c.mix.bypass},
            {"noise", c.mix.reduceNoise},
            {"low", c.mix.eq[0]},
            {"mid", c.mix.eq[1]},
            {"high", c.mix.eq[2]},
            {"animation", c.look.graphic.animation},
            {"edge", c.look.graphic.edge},
            {"palette", c.look.graphic.palette},
            {"titleSize", c.look.graphic.size},
            {"gain", c.mix.gain},
            {"pan", c.mix.pan},
            {"fadeIn", c.mix.fadeIn},
            {"fadeOut", c.mix.fadeOut},
            {"audioCrossfade", c.mix.crossfade},
            {"soundSource", c.sound ? str(c.audioSource().id) : QString()},
            {"soundLead", c.picture && c.sound ? (c.picture->at - c.sound->at) : 0},
            {"soundTail", c.picture && c.sound ? (c.sound->end() - c.picture->end()) : 0},
            {"exposure", c.look.exposure},
            {"contrast", c.look.contrast},
            {"warmth", c.look.warmth},
            {"saturation", c.look.saturation},
            {"midtones", c.look.midtones},
            {"shadows", c.look.tones.shadows},
            {"highlights", c.look.tones.highlights},
            {"tint", c.look.tones.tint},
            {"blacks", c.look.tones.blacks},
            {"whites", c.look.tones.whites},
            {"graphicTitle", str(c.look.graphic.title)},
            {"centered", c.look.graphic.centered},
            {"hasLogo", !c.look.graphic.logoPng.empty()},
            {"pictureIn", c.look.fadeIn},
            {"pictureOut", c.look.fadeOut},
            {"blend", int(c.look.blend)},
            {"speed", c.speed},
            {"dissolve", c.dissolve},
            {"keys", keys}};
}
QVariantMap partRow(const ProjectView& view, const Clip& clip, Part part, bool audio) {
    const auto& seq = view.sequence;
    const bool linked = bool(clip.picture && clip.sound);
    const Clip* nextClip = audio ? seq.audioAfter(clip) : seq.after(clip);
    int dissolvePre = 0, dissolvePost = 0, nextDissolvePre = 0;
    if (audio) {
        if (clip.mix.crossfade > 0) {
            const auto sp = audioTransitionSpan(seq, clip);
            dissolvePre = sp.pre;
            dissolvePost = sp.post;
        }
        if (nextClip && nextClip->mix.crossfade > 0)
            nextDissolvePre = audioTransitionSpan(seq, *nextClip).pre;
    } else {
        if (clip.dissolve > 0) {
            const auto sp = pictureTransitionSpan(seq, clip);
            dissolvePre = sp.pre;
            dissolvePost = sp.post;
        }
        if (nextClip && nextClip->dissolve > 0)
            nextDissolvePre = pictureTransitionSpan(seq, *nextClip).pre;
    }
    QVariantList volKeys;
    if (audio)
        for (const auto& k : clip.mix.volume)
            volKeys.append(QVariantMap{{"frame", k.frame}, {"gain", k.gain}});
    QVariantList motKeys;
    if (!audio)
        for (const auto& k : clip.look.motion)
            motKeys.append(QVariantMap{
                {"frame", k.frame}, {"x", k.x}, {"y", k.y}, {"scale", k.scale}, {"opacity", k.opacity}});
    return {
        {"id", str(clip.id)},
        {"file", str(audio ? clip.audioSource().id : clip.source.id)},
        {"title", label(view, clip)},
        {"audio", audio},
        {"linked", linked},
        {"lane", part.lane},
        {"trackColor", (audio ? seq.audio[part.lane] : seq.video[part.lane]).color},
        {"trackEnabled", audio ? seq.audible(part.lane) : seq.visible(part.lane)},
        {"at", part.at},
        {"first", part.range.first},
        {"end", part.range.end},
        {"maxFrames", audio ? clip.audioAvailable(seq.rate) : clip.available(seq.rate)},
        {"speed", audio ? clip.effectiveAudioSpeed() : clip.speed},
        {"gain", audio ? clip.mix.gain : 1.0},
        {"volumeKeys", volKeys},
        {"motionKeys", motKeys},
        {"dissolve", audio ? 0 : clip.dissolve},
        {"audioCrossfade", audio ? clip.mix.crossfade : 0},
        {"dissolvePre", dissolvePre},
        {"dissolvePost", dissolvePost},
        {"nextDissolve", (!audio && nextClip) ? nextClip->dissolve : 0},
        {"nextAudioCrossfade", (audio && nextClip) ? nextClip->mix.crossfade : 0},
        {"nextDissolvePre", nextDissolvePre},
        {"joined", audio ? (seq.audioBefore(clip) != nullptr) : (seq.before(clip) != nullptr)},
        {"joinedAfter", nextClip != nullptr},
        {"fadeIn", audio ? clip.mix.fadeIn : clip.look.fadeIn},
        {"fadeOut", audio ? clip.mix.fadeOut : clip.look.fadeOut},
        {"otherFadeIn", linked ? (audio ? clip.look.fadeIn : clip.mix.fadeIn) : 0},
        {"otherFadeOut", linked ? (audio ? clip.look.fadeOut : clip.mix.fadeOut) : 0},
        {"otherFrames", linked ? (audio ? clip.picture->range.size() : clip.sound->range.size()) : 0},
        {"soundLead", linked ? (clip.picture->at - clip.sound->at) : 0},
        {"soundTail", linked ? (clip.sound->end() - clip.picture->end()) : 0}};
}
int endOfMain(const Sequence& seq) {
    int last = 0;
    for (const auto& c : seq.clips)
        if (c.picture && c.picture->lane == 0)
            last = std::max(last, c.picture->end());
    return last;
}
} // namespace
const Clip& Studio::clip() const {
    return state->view.sequence.get(active);
}
const MediaFile& Studio::file() const {
    return state->view.library.at(clip().source.id);
}
bool Studio::videoLocked() const {
    if (!state)
        return false;
    if (!occupied())
        return state->view.sequence.video[0].locked;
    return clip().picture && state->view.sequence.video[clip().picture->lane].locked;
}
bool Studio::audioLocked() const {
    if (!state)
        return false;
    if (!occupied())
        return state->view.sequence.audio[0].locked;
    return clip().sound && state->view.sequence.audio[clip().sound->lane].locked;
}
int Studio::extent() const {
    if (!occupied())
        return 0;
    const int base = clipCount() == 1 ? std::max(total(), duration()) : duration();
    const int headroom = std::max(int(std::lround(rate().fps() * 3)), base / 5);
    return base > 0 ? base + headroom : 0;
}
media::PreviewPtr Studio::preview(const QString& source) const {
    if (!state)
        return {};
    auto it =
        state->sources.find(source.isEmpty() && occupied() ? clip().source.id : source.toStdString());
    return it == state->sources.end() ? nullptr : it->second;
}
QString Studio::selectedSourceId() const {
    return (chosen && occupied()) ? str(clip().source.id) : QString();
}
QVariantMap Studio::selectedPart() const {
    if (!occupied())
        return {};
    const auto& c = clip();
    auto map = details(c);
    map["name"] = sourceName();
    map["joined"] = state->view.sequence.before(c) != nullptr;
    map["joinedAfter"] = state->view.sequence.after(c) != nullptr;
    map["audioJoined"] = state->view.sequence.audioBefore(c) != nullptr;
    map["audioJoinedAfter"] = state->view.sequence.audioAfter(c) != nullptr;
    map["videoMaxFrames"] = c.available(rate());
    map["soundMaxFrames"] = c.sound ? c.audioAvailable(rate()) : 0;
    return map;
}
QImage Studio::thumbnail(const QString& id) const {
    if (!state)
        return {};
    const auto item = state->posters.find(id.toStdString());
    return item == state->posters.end() ? QImage{} : item->second;
}
QVariantList Studio::library() const {
    QVariantList items;
    if (!state)
        return items;
    std::map<std::string, int> counts;
    for (const auto& [id, item] : state->view.library)
        ++counts[item.digest];
    // The bin needs only clip IDs and positions, not each clip's entire keyframe list.
    std::map<Id, QVariantList> placements;
    for (const auto& clip : state->view.sequence.clips) {
        const auto include = [&](const Id& file, int at) {
            placements[file].append(QVariantMap{{"id", str(clip.id)}, {"at", at}});
        };
        if (clip.picture)
            include(clip.source.id, clip.picture->at);
        if (clip.sound && (!clip.picture || clip.audioSource().id != clip.source.id))
            include(clip.audioSource().id, clip.sound->at);
    }
    for (const auto* source : binOrder(state->view)) {
        const auto& f = *source;
        items.push_back(
            QVariantMap{{"id", str(f.source.id)},
                        {"name", str(f.name)},
                        {"bin", state->metadata.value(str(f.source.id)).toMap().value("bin", "")},
                        {"tags", state->metadata.value(str(f.source.id)).toMap().value("tags", "")},
                        {"duplicate", counts[f.digest] > 1},
                        {"placements", placements[f.source.id]},
                        {"audio", f.source.hasAudio},
                        {"missing", f.origin == Origin::Link && !QFileInfo::exists(str(f.locator))},
                        {"audioOnly", f.source.audioOnly},
                        {"sample", f.origin == Origin::Sample},
                        {"frames", f.source.available(state->view.sequence.rateFor(f.source))},
                        {"linked", f.origin == Origin::Link},
                        {"seconds", QString::number(f.source.frames / f.source.rate.fps(), 'g', 4)}});
    }
    return items;
}
QVariantList Studio::sequenceList() const {
    QVariantList list;
    if (state)
        for (const auto& cut : state->view.sequences)
            list.append(QVariantMap{{"id", str(cut.id)}, {"title", str(cut.title)}});
    return list;
}
QVariantList Studio::markers() const {
    QVariantList list;
    if (state)
        for (int frame : state->view.sequence.markers)
            list.append(frame);
    return list;
}
QVariantList Studio::visibleParts(int first, int last) const {
    QVariantList list;
    if (!state)
        return list;
    auto add = [&](const Clip& c, const std::optional<Part>& part, bool audio) {
        if (part && part->at < last && part->end() > first)
            list.append(partRow(state->view, c, *part, audio));
    };
    for (const auto& c : state->view.sequence.clips) {
        add(c, c.picture, false);
        add(c, c.sound, true);
    }
    return list;
}
QStringList Studio::selectedIds() const {
    QStringList out;
    if (!chosen || !state)
        return out;
    out.reserve(qsizetype(selection.size()));
    for (const auto& id : selection)
        out.append(str(id));
    return out;
}
std::vector<const Clip*> Studio::selectedUnlockedClips() const {
    std::vector<const Clip*> out;
    if (!state || !chosen || readOnly())
        return out;
    const auto& seq = state->view.sequence;
    for (const auto& id : selection) {
        if (const auto* c = seq.find(id)) {
            const bool vLocked = c->picture && seq.video[c->picture->lane].locked;
            const bool aLocked = c->sound && seq.audio[c->sound->lane].locked;
            if (!vLocked && !aLocked)
                out.push_back(c);
        }
    }
    return out;
}
bool Studio::canRemoveSelected() const {
    return ready() && !readOnly() && !selectedUnlockedClips().empty();
}
void Studio::selectClip(const QString& id) {
    if (!state)
        return;
    if (auto* c = state->view.sequence.find(id.toStdString())) {
        active = c->id;
        selection = {c->id};
        select(true);
    }
}
void Studio::selectSourceClips(const QString& file) {
    if (!state || !occupied())
        return;
    const auto source = file.toStdString();
    std::vector<std::pair<int, Id>> uses;
    for (const auto& c : state->view.sequence.clips) {
        if (c.picture && c.source.id == source)
            uses.emplace_back(c.picture->at, c.id);
        else if (c.sound && c.audioSource().id == source)
            uses.emplace_back(c.sound->at, c.id);
    }
    if (uses.empty())
        return;
    std::ranges::sort(uses);
    selection.clear();
    for (const auto& use : uses)
        selection.push_back(use.second);
    active = selection.front();
    select(true);
    transport.seek(uses.front().first);
}
void Studio::selectAllClips() {
    selectTrack(false, -1);
}
void Studio::selectTrack(bool audio, int lane) {
    if (!state || !occupied())
        return;
    std::vector<const Clip*> all;
    all.reserve(state->view.sequence.clips.size());
    for (const auto& c : state->view.sequence.clips) {
        const auto& part = audio ? c.sound : c.picture;
        if (lane == -1 || (part && part->lane == lane))
            all.push_back(&c);
    }
    std::ranges::sort(all, [](const Clip* a, const Clip* b) {
        if (a->lead().at != b->lead().at)
            return a->lead().at < b->lead().at;
        return a->id < b->id;
    });
    selection.clear();
    selection.reserve(all.size());
    for (const auto* c : all)
        selection.push_back(c->id);
    if (!selection.empty()) {
        if (std::ranges::find(selection, active) == selection.end())
            active = selection.front();
        chosen = true;
    } else {
        chosen = false;
    }
    emit changed();
    if (selection.size() > 1)
        emit notice(QString("Selected %1 clips").arg(selection.size()));
}
void Studio::toggleClipSelection(const QString& id) {
    if (!state || !occupied())
        return;
    const auto* c = state->view.sequence.find(id.toStdString());
    if (!c)
        return;
    if (!chosen)
        selection.clear();
    auto it = std::ranges::find(selection, c->id);
    if (it != selection.end()) {
        selection.erase(it);
        if (selection.empty()) {
            chosen = false;
        } else {
            chosen = true;
            if (active == c->id)
                active = selection.back();
        }
    } else {
        selection.push_back(c->id);
        active = c->id;
        chosen = true;
    }
    emit changed();
}
void Studio::selectRangeTo(const QString& id) {
    if (!state || !occupied())
        return;
    const auto& seq = state->view.sequence;
    const auto* target = seq.find(id.toStdString());
    if (!target)
        return;
    const auto* anchor = chosen ? seq.find(active) : nullptr;
    if (!anchor) {
        selectClip(id);
        return;
    }
    const int minAt = std::min(anchor->lead().at, target->lead().at);
    const int maxEnd = std::max(anchor->lead().end(), target->lead().end());
    const bool samePicLane =
        anchor->picture && target->picture && anchor->picture->lane == target->picture->lane;
    const bool sameAudLane = !anchor->picture && !target->picture && anchor->sound &&
                             target->sound && anchor->sound->lane == target->sound->lane;
    std::vector<const Clip*> picked;
    for (const auto& c : seq.clips) {
        const auto& l = c.lead();
        if (l.end() <= minAt || l.at >= maxEnd)
            continue;
        if (samePicLane && (!c.picture || c.picture->lane != anchor->picture->lane))
            continue;
        if (sameAudLane && (c.picture || !c.sound || c.sound->lane != anchor->sound->lane))
            continue;
        picked.push_back(&c);
    }
    std::ranges::sort(picked, [](const Clip* a, const Clip* b) {
        return a->lead().at < b->lead().at;
    });
    selection.clear();
    for (const auto* c : picked)
        selection.push_back(c->id);
    if (std::ranges::find(selection, target->id) == selection.end())
        selection.push_back(target->id);
    active = target->id;
    chosen = true;
    emit changed();
}
void Studio::removeSelected(bool ripple) {
    auto targets = selectedUnlockedClips();
    if (targets.empty())
        return;
    std::ranges::sort(targets, [](const Clip* a, const Clip* b) {
        if (a->lead().at != b->lead().at)
            return a->lead().at > b->lead().at;
        return a->lead().end() > b->lead().end();
    });
    Edits edits;
    edits.reserve(targets.size());
    for (const auto* c : targets)
        edits.emplace_back(Remove{c->id, ripple});
    dispatch(std::move(edits));
}
void Studio::moveTo(int at, int v, int a, qint64 base) {
    if (!canTrim())
        return;
    if (base != revision())
        return fail("This cut changed. Try the move again.");
    dispatch(Edits{Move{active, at, v, a}}, active, true);
}
void Studio::setSoundRange(int first, int out, int at, int lane) {
    if (!chosen || !clip().sound)
        return;
    if (lane < 0) {
        try {
            lane = freeAudioLane(state->view.sequence, at, at + out - first, clip().sound->lane, active);
        } catch (const std::exception& e) {
            return fail(e.what());
        }
    }
    dispatch(Edits{SoundRange{active, Part{{first, out}, at, lane}}});
}
void Studio::setPictureRange(int first, int out, int at, int lane) {
    if (!chosen || !clip().picture || busy())
        return;
    if (lane < 0)
        lane = clip().picture->lane;
    dispatch(Edits{PictureRange{active, Part{{first, out}, at, lane}}});
}
void Studio::separateSound() {
    separateSoundFor(selectedId());
}
void Studio::separateSoundFor(const QString& clipId) {
    if (!state || readOnly() || busy())
        return;
    const auto targetId = clipId.toStdString();
    const auto* c = state->view.sequence.find(targetId);
    if (!c || !c->picture || !c->sound)
        return;
    auto next = newId();
    dispatch(Edits{SeparateAudio{targetId, next}}, next);
}
QVariantList Studio::linkCandidates(const QString& clipId) const {
    QVariantList result;
    if (!state)
        return result;
    const auto& seq = state->view.sequence;
    const Id id = clipId.isEmpty() ? active : clipId.toStdString();
    const auto* base = seq.find(id);
    if (!base || (base->picture && base->sound))
        return result;
    const bool wantAudio = bool(base->picture);
    const int baseAt = base->lead().at;
    std::vector<const Clip*> hits;
    for (const auto& c : seq.clips) {
        if (c.id == id)
            continue;
        if (wantAudio ? (c.sound && !c.picture) : (c.picture && !c.sound))
            hits.push_back(&c);
    }
    std::ranges::sort(hits, [&](const Clip* a, const Clip* b) {
        return std::abs(a->lead().at - baseAt) < std::abs(b->lead().at - baseAt);
    });
    for (const auto* c : hits) {
        const auto& p = c->lead();
        result.append(QVariantMap{{"id", str(c->id)},
                                  {"title", label(state->view, *c)},
                                  {"at", p.at},
                                  {"end", p.end()},
                                  {"lane", p.lane},
                                  {"frames", p.range.size()},
                                  {"audio", wantAudio},
                                  {"offset", p.at - baseAt}});
    }
    return result;
}
bool Studio::canLink() const {
    if (!canTrim())
        return false;
    const auto& c = clip();
    return bool(c.picture) != bool(c.sound) && !linkCandidates(selectedId()).isEmpty();
}
void Studio::linkClips(const QString& firstId, const QString& secondId) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* a = seq.find(firstId.toStdString());
    const auto* b = seq.find(secondId.toStdString());
    if (!a || !b)
        return fail("Select two clips to link.");
    const Clip* video = (a->picture && !a->sound) ? a : (b->picture && !b->sound) ? b : nullptr;
    const Clip* audio = (a->sound && !a->picture) ? a : (b->sound && !b->picture) ? b : nullptr;
    if (!video || !audio)
        return fail("Choose one picture-only clip and one sound-only clip to link.");
    dispatch(Edits{LinkClips{video->id, audio->id}}, video->id);
}
void Studio::linkSelected() {
    if (!ready() || readOnly() || busy() || !chosen)
        return;
    if (selection.size() == 2 && state) {
        const auto& seq = state->view.sequence;
        const auto* a = seq.find(selection[0]);
        const auto* b = seq.find(selection[1]);
        if (a && b && ((a->picture && !a->sound && b->sound && !b->picture) ||
                       (a->sound && !a->picture && b->picture && !b->sound))) {
            linkClips(str(a->id), str(b->id));
            return;
        }
    }
    if (!canTrim())
        return;
    const auto& c = clip();
    if (c.picture && c.sound)
        return separateSound();
    const auto candidates = linkCandidates(selectedId());
    if (candidates.isEmpty())
        return emit notice("No unlinked clip available to attach.");
    linkClips(selectedId(), candidates.first().toMap()["id"].toString());
}
void Studio::setClipFades(const QString& clipId, int target, int fadeIn, int fadeOut) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c)
        return;
    Edits edits;
    if ((target == 0 || target == 2) && c->picture) {
        const int len = c->picture->range.size();
        const int in = std::clamp(fadeIn, 0, len);
        const int out = std::clamp(fadeOut, 0, len - in);
        auto look = c->look;
        look.fadeIn = in;
        look.fadeOut = out;
        if (look != c->look)
            edits.emplace_back(AdjustLook{c->id, look});
    }
    if ((target == 1 || target == 2) && c->sound) {
        const int len = c->sound->range.size();
        const int in = std::clamp(fadeIn, 0, len);
        const int out = std::clamp(fadeOut, 0, len - in);
        auto mix = c->mix;
        mix.fadeIn = in;
        mix.fadeOut = out;
        if (mix != c->mix)
            edits.emplace_back(AdjustSound{c->id, mix});
    }
    if (!edits.empty())
        dispatch(std::move(edits), c->id);
}
bool planCutTransition(const Sequence& seq, const Clip* videoTarget, const Clip* audioTarget,
                       bool wantVideo, bool wantAudio, int requestedFrames, Edits& edits,
                       QString& noticeOut, QString& errorOut) {
    const auto plan = planTransition(seq, videoTarget ? videoTarget->id : Id{},
                                     audioTarget ? audioTarget->id : Id{}, wantVideo, wantAudio,
                                     requestedFrames);
    if (!plan.ok) {
        errorOut = QString::fromStdString(plan.error);
        return false;
    }
    edits.insert(edits.end(), plan.edits.begin(), plan.edits.end());
    if (!plan.notice.empty())
        noticeOut = QString::fromStdString(plan.notice);
    return true;
}
void Studio::applyTransition(const QString& clipId, const QString& kind, const QString& zone,
                             int frames) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c)
        return;
    const int n = std::max(0, frames);
    const bool wantVideo = kind.startsWith("video-") || kind.startsWith("av-");
    const bool wantAudio = kind.startsWith("audio-") || kind.startsWith("av-");
    const Clip* videoClip = c->picture ? c : nullptr;
    const Clip* audioClip = c->sound ? c : nullptr;
    // If an A/V transition is dropped onto a detached clip, pair it with an aligned opposite clip.
    if (wantVideo && wantAudio) {
        const int baseAt = c->lead().at;
        const int baseEnd = c->lead().end();
        if (!videoClip) {
            for (const auto& other : seq.clips)
                if (other.picture && !other.sound &&
                    (other.picture->at == baseAt || other.picture->end() == baseEnd)) {
                    videoClip = &other;
                    break;
                }
        }
        if (!audioClip) {
            for (const auto& other : seq.clips)
                if (other.sound && !other.picture &&
                    (other.sound->at == baseAt || other.sound->end() == baseEnd)) {
                    audioClip = &other;
                    break;
                }
        }
    }
    Edits edits;
    QString noticeMsg, errMsg;
    const bool isDissolve = kind.endsWith("dissolve") || kind.endsWith("crossfade");
    if (isDissolve) {
        if (!planCutTransition(seq, videoClip, audioClip, wantVideo, wantAudio, n, edits, noticeMsg,
                               errMsg)) {
            if (!errMsg.isEmpty())
                return fail(errMsg);
            return;
        }
    } else {
        const bool doIn = kind.endsWith("-in") || kind.endsWith("-both") ||
                          (zone == "start" && !kind.endsWith("-out"));
        const bool doOut = kind.endsWith("-out") || kind.endsWith("-both") ||
                           (zone == "end" && !kind.endsWith("-in"));
        auto fitPair = [&](int& in, int& out, int len) {
            if (doIn && doOut) {
                const int half = std::min(n, len / 2);
                in = half;
                out = half;
            } else if (doIn) {
                in = std::clamp(n, 0, len);
                out = std::clamp(out, 0, len - in);
            } else if (doOut) {
                out = std::clamp(n, 0, len);
                in = std::clamp(in, 0, len - out);
            }
        };
        if (wantVideo && videoClip) {
            auto look = videoClip->look;
            fitPair(look.fadeIn, look.fadeOut, videoClip->picture->range.size());
            if (look != videoClip->look)
                edits.emplace_back(AdjustLook{videoClip->id, look});
        }
        if (wantAudio && audioClip) {
            auto mix = audioClip->mix;
            fitPair(mix.fadeIn, mix.fadeOut, audioClip->sound->range.size());
            if (mix != audioClip->mix)
                edits.emplace_back(AdjustSound{audioClip->id, mix});
        }
    }
    if (!edits.empty()) {
        if (!noticeMsg.isEmpty())
            dispatch(std::move(edits), c->id, false, [this, noticeMsg] { emit notice(noticeMsg); });
        else
            dispatch(std::move(edits), c->id);
    }
}
void Studio::setLevels(int pictureIn, int pictureOut, int soundIn, int soundOut, double gain) {
    if (!canTrim() || busy())
        return;
    Edits edits;
    auto look = clip().look;
    look.fadeIn = pictureIn;
    look.fadeOut = pictureOut;
    if (clip().picture && look != clip().look)
        edits.emplace_back(AdjustLook{active, look});
    auto mix = clip().mix;
    mix.gain = gain;
    mix.fadeIn = soundIn;
    mix.fadeOut = soundOut;
    if (clip().sound && mix != clip().mix)
        edits.emplace_back(AdjustSound{active, mix});
    if (!edits.empty())
        dispatch(std::move(edits));
}
void Studio::setSound(double gain, double pan, int start, int end) {
    if (!chosen || !clip().sound || busy())
        return;
    auto mix = clip().mix;
    mix.gain = gain;
    mix.pan = pan;
    mix.fadeIn = start;
    mix.fadeOut = end;
    if (mix != clip().mix)
        dispatch(Edits{AdjustSound{active, mix}});
}
void Studio::volumeKey(int frame, double gain, bool remove) {
    if (!chosen || !clip().sound || busy())
        return;
    volumeKeyFor(selectedId(), frame, gain, remove);
}
void Studio::setClipGain(const QString& clipId, double gain) {
    if (!state || readOnly() || busy() || !std::isfinite(gain))
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound || seq.audio[c->sound->lane].locked)
        return;
    auto mix = c->mix;
    mix.gain = std::clamp(std::round(gain * 100.0) / 100.0, 0.0, 4.0);
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id);
}
void Studio::setClipPan(const QString& clipId, double pan) {
    if (!state || readOnly() || busy() || !std::isfinite(pan))
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound || seq.audio[c->sound->lane].locked)
        return;
    auto mix = c->mix;
    mix.pan = std::clamp(std::round(pan * 100.0) / 100.0, -1.0, 1.0);
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id);
}
void Studio::volumeKeyFor(const QString& clipId, int frame, double gain, bool remove) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound || seq.audio[c->sound->lane].locked)
        return;
    const int maxIdx = std::max(0, c->sound->range.size() - 1);
    auto mix = c->mix;
    std::erase_if(mix.volume, [&](auto k) { return k.frame == frame || (remove && frame < 0); });
    if (!remove) {
        if (!std::isfinite(gain))
            return;
        const int clampedFrame = std::clamp(frame, 0, maxIdx);
        const double clampedGain = std::clamp(std::round(gain * 100.0) / 100.0, 0.0, 4.0);
        std::erase_if(mix.volume, [&](auto k) { return k.frame == clampedFrame; });
        mix.volume.push_back({clampedFrame, clampedGain});
        std::ranges::sort(mix.volume, {}, &VolumeKey::frame);
    }
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id);
}
void Studio::dragVolumeFor(const QString& clipId, int original, int frame, double gain) {
    if (!state || readOnly() || busy() || !std::isfinite(gain))
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound || seq.audio[c->sound->lane].locked)
        return;
    auto mix = c->mix;
    if (!std::erase_if(mix.volume, [&](auto k) { return k.frame == original; }))
        return;
    const int clampedFrame = std::clamp(frame, 0, std::max(0, c->sound->range.size() - 1));
    const double clampedGain = std::clamp(std::round(gain * 100.0) / 100.0, 0.0, 4.0);
    std::erase_if(mix.volume, [&](auto k) { return k.frame == clampedFrame; });
    mix.volume.push_back({clampedFrame, clampedGain});
    std::ranges::sort(mix.volume, {}, &VolumeKey::frame);
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id);
}
void Studio::shiftVolumeSegment(const QString& clipId, int leftFrame, int rightFrame,
                                double deltaGain) {
    if (!state || readOnly() || busy() || !std::isfinite(deltaGain))
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound || seq.audio[c->sound->lane].locked)
        return;
    auto mix = c->mix;
    if (mix.volume.empty()) {
        mix.gain = std::clamp(std::round((mix.gain + deltaGain) * 100.0) / 100.0, 0.0, 4.0);
    } else {
        bool touched = false;
        for (auto& k : mix.volume) {
            if (k.frame >= leftFrame && k.frame <= rightFrame) {
                k.gain = std::clamp(std::round((k.gain + deltaGain) * 100.0) / 100.0, 0.0, 4.0);
                touched = true;
            }
        }
        if (!touched) {
            if (leftFrame < mix.volume.front().frame)
                mix.volume.front().gain =
                    std::clamp(std::round((mix.volume.front().gain + deltaGain) * 100.0) / 100.0, 0.0, 4.0);
            else if (rightFrame > mix.volume.back().frame)
                mix.volume.back().gain =
                    std::clamp(std::round((mix.volume.back().gain + deltaGain) * 100.0) / 100.0, 0.0, 4.0);
        }
    }
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id);
}
void Studio::addVolumeKeyAtPlayhead() {
    if (!chosen || !occupied() || readOnly() || busy() || !clip().sound)
        return;
    const auto& c = clip();
    const int local = transport.position() - c.sound->at;
    if (local < 0 || local >= c.sound->range.size())
        return;
    double value = 1.0;
    const auto& keys = c.mix.volume;
    if (!keys.empty()) {
        auto it = std::ranges::lower_bound(keys, local, {}, &VolumeKey::frame);
        if (it == keys.end())
            value = keys.back().gain;
        else if (it == keys.begin())
            value = it->gain;
        else {
            const auto prev = std::prev(it);
            value = std::lerp(prev->gain, it->gain,
                              double(local - prev->frame) / std::max(1, it->frame - prev->frame));
        }
    }
    volumeKeyFor(str(c.id), local, value, false);
}
void Studio::addMotionKeyAtPlayhead() {
    if (!chosen || !occupied() || readOnly() || busy() || !clip().picture)
        return;
    const auto& c = clip();
    const int local = transport.position() - c.picture->at;
    if (local < 0 || local >= c.picture->range.size())
        return;
    const auto m = motionAt(c.look, local);
    setKey(local, m.x, m.y, m.scale, m.opacity);
}
void Studio::moveMotionKey(const QString& clipId, int originalFrame, int newFrame) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->picture || seq.video[c->picture->lane].locked)
        return;
    auto look = c->look;
    const auto found = std::ranges::find(look.motion, originalFrame, &Motion::frame);
    if (found == look.motion.end())
        return;
    Motion moved = *found;
    moved.frame = std::clamp(newFrame, 0, std::max(0, c->picture->range.size() - 1));
    look.motion.erase(found);
    std::erase_if(look.motion, [&](const Motion& k) { return k.frame == moved.frame; });
    look.motion.push_back(moved);
    std::ranges::sort(look.motion, {}, &Motion::frame);
    if (look != c->look)
        dispatch(Edits{AdjustLook{c->id, look}}, c->id);
}
void Studio::applyClipSound(const QString& id, const QVariantMap& sound) {
    if (!canTrim() || busy() || id != selectedId() || !clip().sound)
        return;
    // A stored preset may outlive the project it came from. Validate it before making a single edit.
    const auto input = QJsonObject::fromVariantMap(sound);
    const auto finite = [&](const QString& key) {
        return input[key].isDouble() && std::isfinite(input[key].toDouble());
    };
    if (!finite("gain") || !finite("pan") || !finite("low") || !finite("mid") || !finite("high") ||
        !input["noise"].isBool() || !input["bypass"].isBool() || input["fadeIn"].toInt(-1) < 0 ||
        input["fadeOut"].toInt(-1) < 0)
        return fail("Copy sound settings from another clip first.");
    auto mix = clip().mix;
    mix.gain = input["gain"].toDouble();
    mix.pan = input["pan"].toDouble();
    mix.eq = {input["low"].toDouble(), input["mid"].toDouble(), input["high"].toDouble()};
    mix.bypass = input["bypass"].toBool();
    mix.reduceNoise = input["noise"].toBool();
    const int frames = clip().sound->range.size();
    mix.fadeIn = std::min(frames, input["fadeIn"].toInt());
    mix.fadeOut = std::min(frames - mix.fadeIn, input["fadeOut"].toInt());
    if (mix != clip().mix)
        dispatch(Edits{AdjustSound{active, mix}});
}
void Studio::equalize(double low, double mid, double high) {
    if (!chosen || !clip().sound || busy())
        return;
    auto mix = clip().mix;
    mix.eq = {low, mid, high};
    if (mix != clip().mix)
        dispatch(Edits{AdjustSound{active, mix}});
}
void Studio::setGrade(const QString& id, const QVariantMap& grade) {
    if (!canTrim() || selectedId() != id || !clip().picture)
        return fail("Select an unlocked video clip to color.");
    auto next = clip().look;
    bool valid = true;
    const auto value = [&](const QString& key) {
        bool ok = false;
        const auto n = grade.value(key).toDouble(&ok);
        valid &= ok && std::isfinite(n);
        return n;
    };
    next.exposure = value("exposure");
    next.contrast = value("contrast");
    next.warmth = value("warmth");
    next.saturation = value("saturation");
    next.midtones = value("midtones");
    next.tones = {value("shadows"), value("highlights"), value("tint"), value("blacks"),
                  value("whites")};
    if (!valid)
        return fail("Check the color settings for this clip.");
    if (next != clip().look)
        dispatch(Edits{AdjustLook{active, next}});
}
void Studio::setLook(double ev, double contrast, double warmth, double saturation, double mid, int in,
                     int out, int blend) {
    if (!chosen || !clip().picture)
        return;
    dispatch(Edits{AdjustLook{active, Look{ev, contrast, warmth, saturation, mid, in, out, Blend(blend),
                                           clip().look.motion, clip().look.tones, clip().look.graphic}}});
}
void Studio::setKey(int frame, double x, double y, double scale, double opacity) {
    if (!chosen || !clip().picture)
        return;
    auto look = clip().look;
    std::erase_if(look.motion, [&](auto k) { return k.frame == frame; });
    look.motion.push_back({frame, x, y, scale, opacity});
    std::ranges::sort(look.motion, {}, &Motion::frame);
    dispatch(Edits{AdjustLook{active, look}});
}
void Studio::removeKey(int frame) {
    if (!chosen || !clip().picture)
        return;
    auto look = clip().look;
    std::erase_if(look.motion, [&](auto k) { return frame < 0 || k.frame == frame; });
    dispatch(Edits{AdjustLook{active, look}});
}
void Studio::markAt(int frame) {
    if (!occupied())
        return;
    const auto& points = state->view.sequence.markers;
    dispatch(Edits{Marker{frame, !std::binary_search(points.begin(), points.end(), frame)}});
}
bool Studio::hasMarker(int frame) const {
    if (!state)
        return false;
    const auto& points = state->view.sequence.markers;
    return std::binary_search(points.begin(), points.end(), frame);
}
int Studio::snap(int frame, int tolerance, const QString& omit) const {
    return state ? nearestSnap(state->view.sequence, frame, tolerance, transport.position(),
                               omit.toStdString())
                 : frame;
}
void Studio::duplicateSequence(const QString& name) {
    if (!state)
        return;
    dispatch(Draft{newId(), name.trimmed().toStdString(), {}});
}
void Studio::switchCut(const QString& id) {
    if (!state || readOnly() || id == sequenceId())
        return;
    run("Opening cut", false, [this, id](Workspace& w, const media::Work& work) {
        return [this, next = w.switchCut(id.toStdString(), work)] { publish(next); };
    });
}

void Studio::appendMedia(const QStringList& ids) {
    if (!state || busy() || readOnly() || ids.isEmpty())
        return;
    if (ids.size() + clipCount() > maxClips)
        return fail("Select fewer files for this cut.");
    auto staged = state->view.sequence;
    int tail = endOfMain(staged);
    const int soundStart = occupied() ? transport.position() : 0;
    Edits edits;
    Id focus;
    try {
        for (const auto& id : ids) {
            const auto found = state->view.library.find(id.toStdString());
            if (found == state->view.library.end())
                return fail("The file list changed. Select the group again.");
            const auto& file = found->second;
            if (file.origin == Origin::Link && !QFileInfo(str(file.locator)).isFile())
                return fail("Reconnect " + str(file.name) + " before adding this group.");
            const auto& src = file.source;
            staged.rate = staged.rateFor(src);
            const int at = src.audioOnly ? soundStart : tail;
            const auto shape = src.audioOnly ? creative::Shape{} : production->takeShape(id);
            auto c = shapedClip(newId(), src, shape, staged.rate, at);
            if (c.end() > maxFrames ||
                staged.rate.sampleAt(c.end()) > Sample(maxProgramSeconds) * sampleRate)
                return fail("The selected group would exceed the timeline duration limit.");
            if (c.sound)
                c.sound->lane = src.audioOnly ? independentAudioLane(staged, at, c.end())
                                              : freeAudioLane(staged, at, c.end());
            if (c.picture)
                tail = c.end();
            focus = c.id;
            staged.clips.push_back(c);
            edits.emplace_back(Place{std::move(c)});
        }
    } catch (const std::exception& error) {
        return fail(QString::fromUtf8(error.what()));
    }
    dispatch(std::move(edits), focus, true, [this, count = ids.size()] {
        emit notice(QString("Placed %1 file%2").arg(count).arg(count == 1 ? "" : "s"));
    });
}
void Studio::place(const QString& fileId, const QString& mode, int start, int length) {
    placeWithResult(fileId, mode, start, length, {});
}
void Studio::placeOnTracks(const QString& fileId, int start, int length, int video, int audio) {
    placeWithResult(fileId, video == -1 ? "sound" : "here", start, length, {},
                    Destinations{video, audio});
}
void Studio::placeWithResult(const QString& fileId, const QString& mode, int start, int length,
                             Finish after, std::optional<Destinations> target) {
    if (!state || readOnly() || busy())
        return;
    const auto& view = state->view;
    const auto entry = view.library.find(fileId.toStdString());
    if (entry == view.library.end())
        return fail("Select a file in the project bin first.");
    const auto& src = entry->second.source;
    const auto& seq = view.sequence;
    // Only a new timeline takes its rate from its first clip.
    const auto clock = seq.rateFor(src);
    const auto count = src.available(clock);
    if (start < 0 || start >= count || length < 0 || length > count - start)
        return fail("Pick a shorter source range.");
    // A take brings the look it got on the shot board, and its trim and speed unless a range was picked.
    const bool whole = start == 0 && length == 0;
    auto shape = src.audioOnly || mode == "sound" ? creative::Shape{} : production->takeShape(fileId);
    if (!whole) {
        shape.part = {};
        shape.speed = 100;
    }
    Span range{start, length ? start + length : count};
    if (shape.timed())
        range = shapedClip({}, src, shape, clock).picture->range;
    length = range.size();
    int at = mode == "append" && !src.audioOnly ? endOfMain(seq) : transport.position();
    if (!occupied())
        at = 0;
    auto placement = Placement::Gap;
    int lane = 0;
    if (mode == "overlay")
        lane = 1;
    else if (mode == "insert")
        placement = Placement::Insert;
    else if (mode == "overwrite")
        placement = Placement::Overwrite;
    else if (mode != "append" && mode != "here" && mode != "sound")
        return fail("Choose an insertion mode.");
    const auto id = newId();
    const auto item = [&](int sound) {
        auto clip = shapedClip(id, src, shape, clock, at, lane, sound);
        for (auto* part : {&clip.picture, &clip.sound})
            if (*part)
                (*part)->range = range;
        return clip;
    };
    if (target) {
        const auto [video, audio] = *target;
        if (video < -1 || video >= videoTracks || audio < -1 || audio >= audioTracks ||
            (video == -1 && audio == -1) || (video >= 0 && src.audioOnly) ||
            (audio >= 0 && !src.hasAudio))
            return fail("Choose an available video or sound track for this source.");
        lane = video;
        return dispatch(Edits{Place{item(audio)}}, id, true, std::move(after));
    }
    int a = -1;
    if (src.hasAudio) {
        try {
            // Inserting moves clips aside. Look for room among the clips as they will lie.
            a = placement != Placement::Gap
                    ? freeAudioLane(applyEdits(seq, Edits{Place{item(-1), placement}}), at, at + length)
                : src.audioOnly || mode == "sound" ? independentAudioLane(seq, at, at + length)
                                                   : freeAudioLane(seq, at, at + length);
        } catch (const std::exception& e) {
            return fail(e.what());
        }
    }
    if (mode == "sound")
        lane = -1;
    dispatch(Edits{Place{item(a), placement}}, id, true, std::move(after));
}
void Studio::previewEdge(int frame) {
    if (!ready() || !clip().picture)
        return;
    transport.previewFrom(preview(), clip().frameAt(std::clamp(frame, 0, total() - 1), rate()));
}
QVariantMap Studio::transformAt(int frame) const {
    if (!occupied() || !clip().picture)
        return {};
    const auto value = motionAt(clip().look, frame);
    return {{"x", value.x}, {"y", value.y}, {"scale", value.scale}, {"opacity", value.opacity}};
}
QVariantList Studio::histogram(int channel) const {
    if (channel < 0 || channel > 3)
        return {};
    auto image = transport.picture();
    if (image.isNull())
        return {};
    const qint64 key = image.cacheKey();
    if (key != histogramKey || histogramCache[0].isEmpty()) {
        if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32 &&
            image.format() != QImage::Format_ARGB32_Premultiplied)
            image = image.convertToFormat(QImage::Format_RGB32);
        std::array<std::array<int, 64>, 4> bins{};
        const int h = image.height();
        const int w = image.width();
        for (int y = 0; y < h; y += 5) {
            const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < w; x += 5) {
                const QRgb p = line[x];
                const int r = qRed(p);
                const int g = qGreen(p);
                const int b = qBlue(p);
                const int luma = (11 * r + 16 * g + 5 * b) >> 5;
                ++bins[0][luma >> 2];
                ++bins[1][r >> 2];
                ++bins[2][g >> 2];
                ++bins[3][b >> 2];
            }
        }
        for (int c = 0; c < 4; ++c) {
            QVariantList list;
            list.reserve(64);
            const int peak = std::max(1, *std::max_element(bins[c].begin(), bins[c].end()));
            const double inv = 1.0 / double(peak);
            for (int count : bins[c])
                list.append(std::sqrt(double(count) * inv));
            histogramCache[c] = std::move(list);
        }
        histogramKey = key;
    }
    return histogramCache[channel];
}
double Studio::meter(int channel) const {
    if (!ready() || !hasAudio() || channel < 0 || channel > 1 || transport.muted())
        return 0;
    const auto start = (clipCount() == 1 && !state->preview->virtualFrames) ? first() : 0;
    auto s = rate().sampleAt(transport.position() + start);
    const auto& pcm = state->preview->pcm;
    int max = 0;
    for (Sample i = s; i < s + 1024 && i * 4 + 4 <= pcm.size(); ++i)
        max = std::max(max,
                       std::abs(int(qFromLittleEndian<qint16>(pcm.constData() + i * 4 + 2 * channel))));
    return double(max) / 32768;
}
} // namespace aureon::desktop

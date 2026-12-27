// Everyday clip actions: speed, joins, order, copies, captions and frame shape.
#include "Studio.hpp"
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
namespace {
bool inside(const Clip& clip, int frame) {
    return frame > clip.lead().at && frame < clip.lead().end();
}
bool unlocked(const Sequence& seq, const Clip& clip) {
    return !(clip.picture && seq.video[clip.picture->lane].locked) &&
           !(clip.sound && seq.audio[clip.sound->lane].locked);
}
Look graded(Look look, const Look& from) {
    look.exposure = from.exposure;
    look.contrast = from.contrast;
    look.warmth = from.warmth;
    look.saturation = from.saturation;
    look.midtones = from.midtones;
    look.tones = from.tones;
    return look;
}
std::vector<Id> soundBeds(const Sequence& seq) {
    std::vector<Id> beds;
    for (const auto& c : seq.clips)
        if (!c.picture)
            beds.push_back(c.id);
    return beds;
}
} // namespace

// The selected clip when the playhead is inside it, otherwise the topmost picture there.
const Clip* Studio::underPlayhead(int frame) const {
    if (!ready() || readOnly())
        return nullptr;
    const auto& seq = state->view.sequence;
    if (chosen && inside(clip(), frame))
        return unlocked(seq, clip()) ? &clip() : nullptr;
    for (int lane = videoTracks - 1; lane >= 0; --lane)
        if (const auto* c = seq.at(lane, frame); c && inside(*c, frame) && unlocked(seq, *c))
            return c;
    return nullptr;
}
bool Studio::canSplit() const {
    return underPlayhead(transport.position());
}
void Studio::splitAt(int position) {
    if (!ready() || readOnly() || busy())
        return;
    if (chosen && selection.size() > 1) {
        auto targets = selectedUnlockedClips();
        Edits edits;
        Id lastId;
        for (const auto* c : targets) {
            if (inside(*c, position)) {
                auto id = newId();
                edits.emplace_back(Split{c->id, position, id});
                lastId = id;
            }
        }
        if (!edits.empty()) {
            dispatch(std::move(edits), edits.size() == 1 ? lastId : Id{});
            return;
        }
    }
    const auto* target = underPlayhead(position);
    if (!target)
        return;
    const auto id = newId();
    dispatch(Edits{Split{target->id, position, id}}, id);
}
void Studio::splitClipAt(const QString& clipId, int frame) {
    if (!ready() || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* target = seq.find(clipId.toStdString());
    if (!target || !unlocked(seq, *target) || !inside(*target, frame))
        return;
    const auto id = newId();
    dispatch(Edits{Split{target->id, frame, id}}, id);
}
void Studio::nudgeSelected(int deltaFrames) {
    if (!ready() || readOnly() || busy() || deltaFrames == 0)
        return;
    auto targets = selectedUnlockedClips();
    if (targets.empty())
        return;
    int minLead = std::numeric_limits<int>::max();
    for (const auto* c : targets) {
        minLead = std::min(minLead, c->lead().at);
        if (c->sound)
            minLead = std::min(minLead, c->sound->at);
    }
    const int d = deltaFrames < 0 ? -std::min(-deltaFrames, minLead) : deltaFrames;
    if (d == 0)
        return;
    std::ranges::sort(targets, [&](const Clip* a, const Clip* b) {
        return d > 0 ? a->lead().at > b->lead().at : a->lead().at < b->lead().at;
    });
    Edits edits;
    edits.reserve(targets.size());
    for (const auto* c : targets) {
        edits.emplace_back(Move{c->id, c->lead().at + d, c->picture ? c->picture->lane : 0,
                              c->sound ? c->sound->lane : 0});
    }
    try {
        applyEdits(state->view.sequence, edits);
    } catch (const std::exception&) {
        return fail("Cannot nudge into another clip on that track.");
    }
    dispatch(std::move(edits));
}
void Studio::moveSelectedTrack(int deltaLane) {
    if (!ready() || readOnly() || busy() || deltaLane == 0)
        return;
    auto targets = selectedUnlockedClips();
    if (targets.empty())
        return;
    auto laneOf = [](const Clip* c) { return c->picture ? c->picture->lane : c->sound->lane; };
    std::ranges::sort(targets, [&](const Clip* a, const Clip* b) {
        return deltaLane > 0 ? laneOf(a) > laneOf(b) : laneOf(a) < laneOf(b);
    });
    Edits edits;
    for (const auto* c : targets) {
        int v = c->picture ? c->picture->lane : 0;
        int a = c->sound ? c->sound->lane : 0;
        if (c->picture) {
            const int next = std::clamp(v + deltaLane, 0, videoTracks - 1);
            if (next == v)
                continue;
            v = next;
        } else if (c->sound) {
            const int next = std::clamp(a + deltaLane, 0, audioTracks - 1);
            if (next == a)
                continue;
            a = next;
        }
        edits.emplace_back(Move{c->id, c->lead().at, v, a});
    }
    if (edits.empty())
        return;
    try {
        applyEdits(state->view.sequence, edits);
    } catch (const std::exception&) {
        return fail("Cannot move clip onto an occupied or locked track.");
    }
    dispatch(std::move(edits));
}
void Studio::applyTransitionToSelected(const QString& kind, int frames) {
    if (!ready() || readOnly() || busy())
        return;
    if (!chosen || selection.size() <= 1) {
        if (chosen && !active.empty())
            applyTransition(QString::fromStdString(active), kind, "cut", frames);
        return;
    }
    const bool wantVideo = kind.startsWith("video-") || kind.startsWith("av-");
    const bool wantAudio = kind.startsWith("audio-") || kind.startsWith("av-");
    auto targets = selectedUnlockedClips();
    std::ranges::sort(targets, [](const Clip* a, const Clip* b) {
        return a->lead().at < b->lead().at;
    });
    std::vector<Id> ids;
    ids.reserve(targets.size());
    for (const auto* c : targets)
        ids.push_back(c->id);
    Sequence sim = state->view.sequence;
    Edits allEdits;
    int applied = 0;
    for (const auto& id : ids) {
        const auto* c = sim.find(id);
        if (!c)
            continue;
        const bool hasPrev = (wantVideo && c->picture && sim.before(*c)) ||
                             (wantAudio && c->sound && sim.audioBefore(*c));
        if (!hasPrev)
            continue;
        Edits step;
        QString nMsg, eMsg;
        if (planCutTransition(sim, c->picture ? c : nullptr, c->sound ? c : nullptr, wantVideo,
                              wantAudio, std::max(0, frames), step, nMsg, eMsg) &&
            !step.empty()) {
            try {
                sim = applyEdits(sim, step);
                allEdits.insert(allEdits.end(), step.begin(), step.end());
                ++applied;
            } catch (const std::exception&) {
            }
        }
    }
    if (allEdits.empty())
        return emit notice("Place selected clips adjacent to each other to add transitions.");
    dispatch(std::move(allEdits), {}, false, [this, applied] {
        emit notice(applied == 1 ? "Added 1 transition"
                                 : QString("Added %1 transitions").arg(applied));
    });
}
void Studio::seekMarker(int direction) {
    if (!ready() || direction == 0)
        return;
    const int here = transport.position();
    std::optional<int> best;
    for (int m : state->view.sequence.markers) {
        if (direction > 0 ? m <= here : m >= here)
            continue;
        if (!best || std::abs(m - here) < std::abs(*best - here))
            best = m;
    }
    if (best)
        transport.seek(*best);
}
void Studio::trimToPlayhead(bool start, bool ripple) {
    const int position = transport.position();
    const auto* target = underPlayhead(position);
    if (!target)
        return fail("Place the playhead inside an unlocked clip first.");
    const auto& part = target->lead();
    auto range = part.range;
    (start ? range.first : range.end) = part.sourceFrame(position);
    const int landing = start && ripple ? part.at : position;
    dispatch(Edits{Trim{target->id, range, ripple}}, target->id, false,
             [this, landing] { transport.seek(landing); });
}
void Studio::seekCut(int direction) {
    if (!ready())
        return;
    const int here = transport.position();
    std::optional<int> best;
    const auto visit = [&](int frame) {
        if (direction > 0 ? frame <= here : frame >= here)
            return;
        if (!best || std::abs(frame - here) < std::abs(*best - here))
            best = frame;
    };
    visit(0);
    visit(duration() - 1);
    for (const auto& c : state->view.sequence.clips)
        for (const auto& part : {c.picture, c.sound})
            if (part) {
                visit(part->at);
                visit(std::min(part->end(), duration() - 1));
            }
    if (best)
        transport.seek(*best);
}
void Studio::setSpeed(int percent, bool ripple) {
    if (!canTrim() || busy() || percent == clip().speed)
        return;
    dispatch(Edits{Retime{active, percent, ripple}}, active);
}
QVariantMap Studio::durationFit(int frames, bool ripple) const {
    if (!canTrim() || selectedCount() != 1)
        return {{"issue", "Select one unlocked clip."}};
    try {
        const auto fit = Retime::fit(clip(), frames, ripple);
        const auto next = applyEdits(state->view.sequence, Edits{fit});
        return {{"speed", fit.speed}, {"trim", fit.edgeTrim(clip())}, {"length", next.length()}};
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Studio::applyDurationFit(const QString& id, int frames, bool ripple, qint64 version) {
    if (busy() || !canTrim() || selectedCount() != 1 || selectedId() != id || version != revision())
        return fail("The clip changed. Review its duration again.");
    try {
        dispatch(Edits{Retime::fit(clip(), frames, ripple)}, active);
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
    }
}
void Studio::setDissolve(int frames) {
    setDissolveFor(selectedId(), frames, false);
}
void Studio::setDissolveFor(const QString& clipId, int frames, bool includeAudio) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->picture)
        return;
    Edits edits;
    QString noticeMsg, errMsg;
    const bool wantAudio = includeAudio && c->sound;
    if (!planCutTransition(seq, c, wantAudio ? c : nullptr, true, wantAudio, std::max(0, frames), edits,
                           noticeMsg, errMsg)) {
        if (!errMsg.isEmpty())
            return fail(errMsg);
        return;
    }
    if (!edits.empty()) {
        if (!noticeMsg.isEmpty())
            dispatch(std::move(edits), c->id, false, [this, noticeMsg] { emit notice(noticeMsg); });
        else
            dispatch(std::move(edits), c->id);
    }
}
void Studio::setAudioCrossfade(const QString& clipId, int frames) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound)
        return;
    Edits edits;
    QString noticeMsg, errMsg;
    if (!planCutTransition(seq, nullptr, c, false, true, std::max(0, frames), edits, noticeMsg, errMsg)) {
        if (!errMsg.isEmpty())
            return fail(errMsg);
        return;
    }
    if (!edits.empty()) {
        if (!noticeMsg.isEmpty())
            dispatch(std::move(edits), c->id, false, [this, noticeMsg] { emit notice(noticeMsg); });
        else
            dispatch(std::move(edits), c->id);
    }
}
void Studio::rearrange(const QString& id, int at, qint64 base) {
    if (!state || busy())
        return;
    if (base != revision())
        return fail("This cut changed. Try the move again.");
    const auto target = id.toStdString();
    dispatch(Edits{Reorder{target, at}}, target);
}
void Studio::dropClip(int at, int video, int audio, qint64 base) {
    if (!canTrim() || busy())
        return;
    if (base != revision())
        return fail("This cut changed. Try the move again.");
    const auto& seq = state->view.sequence;
    const auto& moved = clip();
    const auto fits = [&](const Edits& edits) {
        try {
            applyEdits(seq, edits);
            return true;
        } catch (const std::exception&) {
            return false;
        }
    };
    if (moved.picture && moved.sound) {
        const int start = std::max(0, moved.sound->at + at - moved.lead().at);
        try {
            audio = freeAudioLane(seq, start, start + moved.sound->range.size(), audio, active);
        } catch (const std::exception& e) {
            return fail(e.what());
        }
    }
    if (fits(Edits{Move{active, at, video, audio}}) || !moved.picture || video != moved.picture->lane)
        return moveTo(at, video, audio, base);
    if (!fits(Edits{Reorder{active, at}})) {
        transport.seek(transport.position());
        return emit notice("Drag past the middle of a clip to trade places with it.");
    }
    rearrange(QString::fromStdString(active), at, base);
}
void Studio::closeGap(int frame) {
    if (!ready() || busy())
        return;
    const auto& seq = state->view.sequence;
    Span gap{0, 0};
    for (const auto& c : seq.clips) {
        if (!c.picture)
            continue;
        if (c.picture->covers(frame))
            return fail("Place the playhead in an empty space between pictures.");
        if (c.picture->end() <= frame)
            gap.first = std::max(gap.first, c.picture->end());
        else if (gap.end == 0 || c.picture->at < gap.end)
            gap.end = c.picture->at;
    }
    if (gap.end <= gap.first)
        return fail("There is no later picture to bring forward.");
    dispatch(Edits{CutTime{{gap}, newId(), soundBeds(seq)}}, {}, false,
             [this, at = gap.first] { transport.seek(at); });
}

void Studio::copySelected() {
    if (!chosen || !occupied() || !state)
        return;
    std::vector<const Clip*> picked;
    for (const auto& id : selection)
        if (const auto* c = state->view.sequence.find(id))
            picked.push_back(c);
    if (picked.empty())
        return;
    std::ranges::sort(picked, [](const Clip* a, const Clip* b) {
        return a->lead().at < b->lead().at;
    });
    copiedClips.clear();
    copiedClips.reserve(picked.size());
    for (const auto* c : picked)
        copiedClips.push_back(*c);
    emit clipboardChanged();
}
void Studio::cutSelected(bool ripple) {
    if (!canRemoveSelected() || busy())
        return;
    copySelected();
    removeSelected(ripple);
}
void Studio::insertCopy(Clip copy, int at) {
    const auto& seq = state->view.sequence;
    const int shift = at - copy.lead().at;
    copy.id = newId();
    for (auto* part : {&copy.picture, &copy.sound})
        if (*part)
            (*part)->at += shift;
    if (copy.sound && copy.sound->at < 0)
        return fail("The sound of this clip starts too early to fit here.");
    const auto id = copy.id;
    try {
        if (!copy.picture)
            copy.sound->lane = freeAudioLane(seq, copy.sound->at, copy.sound->end(), copy.sound->lane);
        const auto mode = copy.picture ? Placement::Insert : Placement::Gap;
        dispatch(Edits{Place{std::move(copy), mode}}, id, true);
    } catch (const std::exception& e) {
        fail(e.what());
    }
}
void Studio::insertCopies(const std::vector<Clip>& copies, int targetAt) {
    if (copies.empty() || !state)
        return;
    if (copies.size() == 1) {
        insertCopy(copies.front(), targetAt);
        return;
    }
    const int baseAt = copies.front().lead().at;
    const int shift = targetAt - baseAt;
    Sequence sim = state->view.sequence;
    auto laneOverlaps = [&](const Clip& c) {
        if (!c.picture)
            return false;
        for (const auto& existing : sim.clips) {
            if (existing.picture && existing.picture->lane == c.picture->lane &&
                existing.picture->at < c.picture->end() && existing.picture->end() > c.picture->at)
                return true;
        }
        return false;
    };
    Edits edits;
    try {
        for (Clip copy : copies) {
            copy.id = newId();
            for (auto* part : {&copy.picture, &copy.sound})
                if (*part)
                    (*part)->at += shift;
            if (copy.sound && copy.sound->at < 0)
                return fail("The sound of this clip starts too early to fit here.");
            const bool overlayGap = copy.picture && copy.picture->lane > 0 && !laneOverlaps(copy);
            const auto mode = (copy.picture && !overlayGap) ? Placement::Insert : Placement::Gap;
            if ((!copy.picture || overlayGap) && copy.sound)
                copy.sound->lane =
                    freeAudioLane(sim, copy.sound->at, copy.sound->end(), copy.sound->lane);
            Edits one{Place{std::move(copy), mode}};
            sim = applyEdits(sim, one);
            edits.push_back(std::move(one.front()));
        }
        dispatch(std::move(edits), {}, false);
    } catch (const std::exception& e) {
        fail(e.what());
    }
}
void Studio::paste() {
    if (!canPaste() || busy())
        return;
    insertCopies(copiedClips, occupied() ? transport.position() : 0);
}
void Studio::duplicateSelected() {
    if (!canRemoveSelected() || busy() || !state)
        return;
    auto targets = selectedUnlockedClips();
    if (targets.empty())
        return;
    if (targets.size() == 1) {
        insertCopy(*targets.front(), targets.front()->lead().end());
        return;
    }
    std::ranges::sort(targets, [](const Clip* a, const Clip* b) {
        return a->lead().at < b->lead().at;
    });
    std::vector<Clip> copies;
    int maxEnd = 0;
    for (const auto* c : targets) {
        copies.push_back(*c);
        maxEnd = std::max(maxEnd, c->lead().end());
    }
    insertCopies(copies, maxEnd);
}
void Studio::pasteGrade(bool everywhere) {
    if (copiedClips.empty() || !copiedClips.front().picture || !ready() || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto& lookSrc = copiedClips.front().look;
    Edits edits;
    for (const auto& c : seq.clips) {
        const bool wanted = everywhere
                                ? !seq.video[c.picture ? c.picture->lane : 0].locked
                                : (chosen && std::ranges::find(selection, c.id) != selection.end() &&
                                   !seq.video[c.picture ? c.picture->lane : 0].locked);
        if (!c.picture || !wanted)
            continue;
        const auto next = graded(c.look, lookSrc);
        if (next != c.look)
            edits.emplace_back(AdjustLook{c.id, next});
    }
    if (edits.empty())
        return emit notice("The color already matches.");
    const auto count = edits.size();
    dispatch(std::move(edits), {}, false, [this, count] {
        emit notice(count == 1 ? "Color matched on 1 clip"
                               : QString("Color matched on %1 clips").arg(count));
    });
}

QVariantMap Studio::frame() const {
    const auto shape = state ? state->view.sequence.frame : Frame{};
    return {{"width", shape.width},
            {"height", shape.height},
            {"fill", shape.fill},
            {"label", shape.width ? QString("%1:%2").arg(shape.width).arg(shape.height) : QString()}};
}
void Studio::setFrame(int width, int height, bool fill) {
    if (!state || busy())
        return;
    const Frame next{width, height, fill};
    if (next != state->view.sequence.frame)
        dispatch(Edits{SetFrame{next}});
}
QVariantMap Studio::captions() const {
    const auto style = state ? state->view.sequence.captions : Captions{};
    return {{"on", style.on},
            {"place", int(style.place)},
            {"size", style.size},
            {"boxed", style.boxed},
            {"highlight", style.highlight}};
}
void Studio::setCaptions(const QVariantMap& style) {
    if (!state || busy())
        return;
    const Captions next{style["on"].toBool(), CaptionPlace(style["place"].toInt()),
                        style["size"].toInt(), style["boxed"].toBool(), style["highlight"].toBool()};
    if (next != state->view.sequence.captions)
        dispatch(Edits{SetCaptions{next}});
}
void Studio::setDuck(int lane, double amount) {
    if (!state || lane < 0 || lane >= audioTracks || busy())
        return;
    auto next = state->view.sequence.audio[lane];
    next.duck = amount;
    dispatch(Edits{TrackMix{lane, next}});
}
QVariantList Studio::exportSizes() const {
    if (!ready())
        return {};
    media::Timeline cut{state->folder, state->view.sequence, state->view.library};
    const auto label = [&] {
        const auto size = cut.canvas();
        return QString("%1 × %2").arg(size.width()).arg(size.height());
    };
    const auto full = cut.canvas();
    QVariantList sizes{QVariantMap{{"side", 0}, {"label", "Full size  ·  " + label()}}};
    for (int side : {2160, 1440, 1080, 720, 480}) {
        if (side >= std::min(full.width(), full.height()))
            continue;
        cut.shortSide = side;
        sizes.append(QVariantMap{{"side", side}, {"label", QString("%1p  ·  ").arg(side) + label()}});
    }
    return sizes;
}
QUrl Studio::suggestedStill() const {
    const QFileInfo movie(localPath(suggestedMovie()));
    return QUrl::fromLocalFile(QString("%1/%2 frame %3.png")
                                   .arg(movie.absolutePath(), movie.completeBaseName())
                                   .arg(transport.position()));
}
void Studio::saveFrame(const QUrl& destination) {
    const auto picture = transport.picture();
    const auto path = localPath(destination);
    if (picture.isNull() || path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !picture.save(&file, "PNG") || !file.commit())
        return fail("Could not save the picture here. Choose another folder.");
    emit notice("Saved " + QFileInfo(path).fileName());
}
} // namespace aureon::desktop

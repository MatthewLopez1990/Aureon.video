#include "Studio.hpp"
#include "core/edit/PrecisionTrim.hpp"
#include "core/edit/RhythmCut.hpp"
#include "media/Codec.hpp"
#include "media/Rhythm.hpp"
#include <algorithm>

namespace aureon::desktop {
using media::ensure;
namespace {
TrimMode typeOf(const QString& code) {
    if (code == "in")
        return TrimMode::RollIn;
    if (code == "out")
        return TrimMode::RollOut;
    if (code == "slide")
        return TrimMode::Slide;
    ensure(code == "slip", "Choose a trim mode.");
    return TrimMode::Slip;
}
QVariantList toList(const std::vector<int>& frames) {
    QVariantList result;
    result.reserve(frames.size());
    for (int f : frames)
        result.append(f);
    return result;
}
struct Grid {
    Span range;
    std::vector<int> points;
};
Grid timing(const Sequence& seq, const QVariantMap& settings) {
    const Span range{settings["first"].toInt(), settings["end"].toInt()};
    ensure(range.end <= seq.length(), "Choose a range inside the film.");
    std::vector<int> hits;
    for (const auto& value : settings["hits"].toList()) {
        bool ok = false;
        int frame = value.toInt(&ok);
        ensure(ok && frame >= 0 && frame <= maxFrames, "Choose valid beat positions.");
        hits.push_back(frame);
    }
    auto points = beatGrid(range, seq.rate, settings["tempo"].toDouble(), settings["every"].toInt(),
                           settings["offset"].toInt(), hits);
    return {range, std::move(points)};
}
} // namespace

QVariantMap Studio::precisionView(const QString& mode, int shift) const {
    try {
        ensure(canTrim() && selectedCount() == 1, "Select one unlocked clip.");
        const auto& seq = state->view.sequence;
        const auto type = typeOf(mode);
        const auto limits = trimLimits(seq, active, type);
        shift = std::clamp(shift, limits.minimum, limits.maximum);
        const auto next = shift ? applyEdits(seq, precisionTrim(seq, active, type, shift)) : seq;
        const auto& c = next.get(active);
        const auto& part = c.lead();
        QVariantList frames;
        if (c.picture) {
            const auto still = [&](const Clip* item, bool tail) -> QVariantMap {
                if (!item)
                    return {};
                const int pos = tail ? item->picture->range.end - 1 : item->picture->range.first;
                return {{"file", QString::fromStdString(item->source.id)},
                        {"frame", item->frameAt(pos, next.rate)}};
            };
            frames << still(next.before(c), true) << still(&c, false) << still(&c, true)
                   << still(next.after(c), false);
        }
        return {{"minimum", limits.minimum},
                {"maximum", limits.maximum},
                {"delta", shift},
                {"in", part.at},
                {"out", part.end()},
                {"first", part.range.first},
                {"last", part.range.end - 1},
                {"stills", frames}};
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
int Studio::requestTrimFrames(const QVariantList& stills) {
    const int request = ++trimRequest;
    if (stills.size() != 4)
        return 0;
    // Take references to the current proxies on the UI thread. The decoder never consults
    // the live project, which may change or close while the slider is moving.
    QList<std::pair<media::PreviewPtr, int>> sources;
    for (const auto& item : stills) {
        const auto row = item.toMap();
        const auto id = row["file"].toString();
        sources.emplaceBack(id.isEmpty() ? nullptr : preview(id), row.value("frame", -1).toInt());
    }
    inspectors.start([this, request, sources = std::move(sources)] {
        QVariantList frames;
        for (const auto& [source, index] : sources) {
            if (trimRequest != request)
                return;
            QImage still;
            try {
                if (source && index >= 0 && index < source->frameCount())
                    still = source->frame(index).scaled(360, 210, Qt::KeepAspectRatio,
                                                        Qt::SmoothTransformation);
            } catch (const std::exception&) {
                // A missing proxy leaves this tile blank. The bounds still describe the edit.
            }
            frames << still;
        }
        QMetaObject::invokeMethod(this, [this, request, frames] {
            if (trimRequest == request)
                emit trimFramesReady(request, frames);
        });
    });
    return request;
}
void Studio::applyPrecision(const QString& id, const QString& mode, int delta, qint64 version) {
    if (!canTrim() || busy() || !delta)
        return;
    if (revision() != version || selectedId() != id || selectedCount() != 1)
        return fail("The clip changed. Review the trim again.");
    try {
        const auto type = typeOf(mode);
        auto edits = precisionTrim(state->view.sequence, active, type, delta);
        dispatch(std::move(edits), active, false, [this, type] {
            const auto& part = clip().lead();
            transport.seek(type == TrimMode::RollOut ? part.end() - 1 : part.at);
        });
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
    }
}
QVariantList Studio::markerDetails() const {
    QVariantList result;
    if (!state)
        return result;
    const auto& seq = state->view.sequence;
    for (int frame : seq.markers) {
        const auto it = seq.markerNotes.find(frame);
        const auto note = it == seq.markerNotes.end() ? MarkerNote{} : it->second;
        result.append(QVariantMap{{"frame", frame},
                                  {"time", timecode(frame)},
                                  {"name", QString::fromStdString(note.name)},
                                  {"color", note.color}});
    }
    return result;
}
void Studio::saveMarker(int from, int to, const QString& text, int color, qint64 base) {
    if (!ready() || busy() || readOnly())
        return;
    if (base != revision() || (from >= 0 && !hasMarker(from)))
        return fail("This cut changed. Reopen the marker list.");
    if (to < 0 || (from != to && (to >= duration() || hasMarker(to))))
        return fail("Choose an unmarked frame inside the cut.");
    Edits edits;
    const MarkerNote note{text.simplified().toStdString(), color};
    if (from != to) {
        if (from >= 0)
            edits.emplace_back(Marker{from, false});
        edits.emplace_back(Marker{to, true});
    } else {
        const auto& notes = state->view.sequence.markerNotes;
        if (notes.contains(from) ? notes.at(from) == note : note == MarkerNote{})
            return;
    }
    if (from == to || note != MarkerNote{})
        edits.emplace_back(NoteMarker{to, note});
    dispatch(std::move(edits), {}, false, [this, to] { transport.seek(to); });
}
void Studio::detectRhythm(int firstFrame, int endFrame) {
    if (!ready() || busy() || !hasAudio())
        return;
    const auto plan = compile(state->view.sequence);
    run("Finding beats", true,
        [this, player = state->preview, plan, firstFrame, endFrame](Workspace&,
                                                                    const media::Work& work) {
            // A direct preview holds the whole original. A composed mix starts at frame zero.
            const auto first = plan.audioStart();
            const auto length = plan.audioSize();
            ensure((first + length) * 4 <= player->pcm.size(),
                   "The preview does not contain all the sound.");
            const auto pcm = QByteArray::fromRawData(player->pcm.constData() + first * 4, length * 4);
            const auto result = media::analyzeRhythm(pcm, plan.source.rate, firstFrame, endFrame, work);
            work.check();
            return [this, report = QVariantMap{{"bpm", result.bpm},
                                               {"confidence", result.confidence},
                                               {"beats", toList(result.beats)},
                                               {"accents", toList(result.accents)}}] {
                emit rhythmFound(report);
            };
        });
}
QVariantMap Studio::rhythmGrid(const QVariantMap& settings) const {
    if (!ready())
        return {};
    try {
        const auto grid = timing(state->view.sequence, settings);
        return {{"points", toList(grid.points)}};
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Studio::applyRhythm(const QVariantMap& settings) {
    if (!ready() || busy() || readOnly())
        return;
    try {
        const auto& seq = state->view.sequence;
        validateBase(seq, settings["sequence"].toString().toStdString(),
                     settings["version"].toLongLong());
        auto grid = timing(seq, settings);
        ensure(!grid.points.empty(), "No beats in this range.");
        const auto action = settings["action"].toString();
        if (action == "mark") {
            std::erase_if(grid.points, [this](int frame) { return hasMarker(frame); });
            ensure(!grid.points.empty(), "These frames are already marked.");
            return dispatch(Edits{AddMarkers{std::move(grid.points)}});
        }
        if (action == "split") {
            ensure(canTrim() && selectedCount() == 1 && settings["clip"] == selectedId(),
                   "Select one unlocked clip to split.");
            return dispatch(rhythmSplit(seq, active, grid.points, newId()), active);
        }
        ensure(action == "cover", "Choose a rhythm edit.");
        std::vector<Source> sources;
        for (const auto& id : settings["files"].toStringList()) {
            const auto file = state->view.library.find(id.toStdString());
            ensure(file != state->view.library.end(), "A file changed. Pick the videos again.");
            sources.push_back(file->second.source);
        }
        const auto edits = rhythmCover(seq, grid.range, grid.points, sources, newId());
        dispatch(
            Draft{newId(), "Rhythm montage " + std::to_string(state->view.sequences.size()), edits});
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
    }
}
} // namespace aureon::desktop

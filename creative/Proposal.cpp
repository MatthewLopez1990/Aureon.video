#include "Assistant.hpp"
#include "media/Codec.hpp"
#include <algorithm>
#include <cmath>
namespace aureon::creative {
namespace {
using media::ensure;
QString spanText(const Part& part, Rate rate) {
    return QString("%1 – %2").arg(QString::fromStdString(rate.timecode(part.at)),
                                  QString::fromStdString(rate.timecode(part.end())));
}
Edit soundEdge(const Sequence& seq, const Clip& c, int frames, bool lead) {
    ensure(c.sound.has_value(), "Select a clip with sound.");
    auto modified = *c.sound;
    if (lead) {
        ensure(
            modified.range.first >= frames && modified.at >= frames,
            "There isn’t enough unused sound before this shot. Try a smaller offset or a later clip.");
        modified.range.first -= frames;
        modified.at -= frames;
    } else {
        ensure(modified.range.end + frames <= c.available(seq.rate),
               "No unused sound remains after this shot. Trim the picture first.");
        modified.range.end += frames;
    }
    modified.lane = freeAudioLane(seq, modified.at, modified.end(), modified.lane, c.id);
    return SoundRange{c.id, modified};
}
Edit change(const Sequence& seq, const Clip& c, const QString& action, int frames) {
    if (action == "lead" || action == "tail")
        return soundEdge(seq, c, frames, action == "lead");
    if (action == "shorten") {
        auto range = c.lead().range;
        ensure(range.size() > frames, "Choose a smaller trim so at least one frame remains.");
        range.end -= frames;
        return Trim{c.id, range, true};
    }
    if (action == "fade") {
        ensure(bool(c.sound), "Select a clip with sound to fade.");
        auto mix = c.mix;
        mix.fadeOut = frames;
        return AdjustSound{c.id, mix};
    }
    ensure(c.picture && (action == "warm" || action == "brighten"),
           "Choose a supported picture adjustment.");
    auto look = c.look;
    if (action == "warm")
        look.warmth = std::min(1., look.warmth + .18);
    else
        look.exposure = std::min(4., look.exposure + .5);
    return AdjustLook{c.id, look};
}
QString description(const Clip& clip, const QString& action, Rate rate) {
    if (action == "lead" || action == "tail")
        return "Sound " + spanText(*clip.sound, rate) + " on A" + QString::number(clip.sound->lane + 1);
    if (action == "fade")
        return QString::number(clip.mix.fadeOut) + " frame fade-out";
    if (action == "shorten")
        return QString::number(clip.lead().range.size()) + " frames";
    if (action == "warm")
        return "Warmth " + QString::number(clip.look.warmth, 'f', 2);
    return "Exposure " + QString::number(clip.look.exposure, 'f', 2) + " EV";
}
} // namespace
Proposal propose(const Sequence& seq, const Id& id, const Suggestion& request) {
    const auto& original = seq.get(id);
    ensure(request.kind == "edit" && request.seconds >= .05 && request.seconds <= 10,
           "Choose a duration from 0.05 to 10 seconds.");
    const int frames = std::max(1, int(std::round(request.seconds * seq.rate.fps())));
    const auto& action = request.action;
    Edits edits{change(seq, original, action, frames)};
    auto next = applyEdits(seq, edits);
    QStringList affected;
    for (const auto& c : next.clips)
        if (c != seq.get(c.id))
            affected.append(QString::fromStdString(c.id));
    const auto before = description(original, action, seq.rate);
    const auto after = description(next.get(id), action, seq.rate);
    const QMap<QString, QString> labels{
        {"lead", "Start sound earlier"}, {"tail", "Let sound continue"},
        {"fade", "Fade sound out"},      {"shorten", "Shorten and close gap"},
        {"warm", "Add warmth"},          {"brighten", "Brighten picture"}};
    return {seq.id, seq.revision, edits, std::move(next), labels.value(action), before, after, affected};
}
Proposal replacement(const ProjectView& view, const Id& id, const Id& source, int first, bool closeGap) {
    const auto& seq = view.sequence;
    const auto& old = seq.get(id);
    const auto file = view.library.find(source);
    ensure(file != view.library.end(), "Keep the take in the bin first.");
    const auto& src = file->second.source;
    ensure(old.picture && !src.audioOnly, "Select a picture clip and a video take.");
    const auto available = src.available(seq.rate);
    ensure(first >= 0 && first < available, "Select a start frame in this take.");
    const auto length = old.picture->range.size();
    const auto used = std::min(length, available - first);
    ensure(used == length || closeGap,
           "This take is shorter. Review a shorter shot or choose another take.");
    Edits edits;
    if (used < length) {
        const int begin = old.picture->range.first;
        edits.emplace_back(Trim{id, {begin, begin + used}, true});
    }
    if (old.sound)
        edits.emplace_back(SeparateAudio{id, newId()});
    auto updated = edits.empty() ? old : applyEdits(seq, edits).get(id);
    updated.source = src;
    updated.speed = 100;
    updated.label = file->second.name;
    updated.picture->range = {first, first + used};
    edits.emplace_back(Replace{std::move(updated)});
    auto next = applyEdits(seq, edits);
    QStringList affected;
    for (const auto& c : seq.clips)
        if (c != next.get(c.id))
            affected.append(QString::fromStdString(c.id));
    auto span = [&](const Clip& c) {
        auto title = c.label.empty() ? view.library.at(c.source.id).name : c.label;
        return QString::fromStdString(title) + " · " + QString::number(c.picture->range.size()) +
               " frames";
    };
    const auto after = span(next.get(id));
    return {seq.id,
            seq.revision,
            std::move(edits),
            std::move(next),
            used < length ? "Replace picture and close gap" : "Replace picture",
            span(old),
            after,
            affected};
}
} // namespace aureon::creative

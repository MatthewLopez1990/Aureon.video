#include "Studio.hpp"
#include <QFileInfo>

namespace aureon::desktop {
namespace {
Lane kind(bool audio) {
    return audio ? Lane::Audio : Lane::Video;
}
QVariantMap trackRow(const Track& t, int lane, bool audio, int count) {
    const auto code = (audio ? "A" : "V") + QString::number(lane + 1);
    const auto label = QString::fromStdString(t.name);
    return {{"audio", audio},
            {"lane", lane},
            {"locked", t.locked},
            {"clips", count},
            {"muted", t.muted},
            {"solo", t.solo},
            {"gain", t.gain},
            {"pan", t.pan},
            {"duck", t.duck},
            {"code", code},
            {"label", label},
            {"color", t.color},
            {"name", label.isEmpty() ? code : code + " · " + label}};
}
} // namespace

QVariantList Studio::tracks() const {
    QVariantList result;
    if (!state)
        return result;
    const auto& s = state->view.sequence;
    std::array<int, videoTracks> pictureCount{};
    std::array<int, audioTracks> soundCount{};
    std::array<QStringList, audioTracks> labels;
    for (const auto& c : s.clips) {
        if (c.picture)
            ++pictureCount.at(c.picture->lane);
        if (!c.sound)
            continue;
        ++soundCount.at(c.sound->lane);
        auto& names = labels.at(c.sound->lane);
        if (names.size() >= 3)
            continue;
        auto name = QString::fromStdString(c.label);
        if (name.isEmpty() || c.soundSource)
            name = QFileInfo(QString::fromStdString(state->view.library.at(c.audioSource().id).name))
                       .completeBaseName();
        if (!names.contains(name))
            names.append(name);
    }
    for (int i = s.trackCount(Lane::Video) - 1; i >= 0; --i)
        result.append(trackRow(s.video[i], i, false, pictureCount[i]));
    const int sounds = s.trackCount(Lane::Audio);
    for (int i = 0; i < sounds; ++i) {
        auto row = trackRow(s.audio[i], i, true, soundCount[i]);
        row["contents"] = labels[i].size() > 2 ? labels[i].first() + " + more" : labels[i].join(" + ");
        result.append(row);
    }
    return result;
}
void Studio::addTrack(bool audio) {
    dispatch(Edits{AddTrack{kind(audio)}});
}
void Studio::removeTrack(bool audio, int index) {
    dispatch(Edits{RemoveTrack{kind(audio), index}});
}
void Studio::shiftTrack(bool audio, int from, int to) {
    dispatch(Edits{ShiftTrack{kind(audio), from, to}});
}
void Studio::labelTrack(bool audio, int index, const QString& name, int color) {
    dispatch(Edits{LabelTrack{kind(audio), index, name.simplified().toStdString(), color}});
}
void Studio::resetTracks(bool audio, const QString& setting) {
    if (!state || (setting != "mute" && setting != "solo" && setting != "lock"))
        return;
    const auto& seq = state->view.sequence;
    Edits edits;
    const auto type = kind(audio);
    const auto count = seq.trackCount(type);
    for (int i = 0; i < count; ++i) {
        auto t = audio ? seq.audio[i] : seq.video[i];
        if (setting == "lock" && t.locked)
            edits.emplace_back(Lock{type, false, i});
        if ((setting == "mute" && t.muted) || (setting == "solo" && t.solo)) {
            (setting == "solo" ? t.solo : t.muted) = false;
            edits.emplace_back(TrackMix{i, t, type});
        }
    }
    if (!edits.empty())
        dispatch(std::move(edits));
}
void Studio::setTrack(int lane, bool mute, bool solo, double gain, double pan) {
    if (!state || lane < 0 || lane >= audioTracks)
        return;
    auto next = state->view.sequence.audio[lane];
    next.muted = mute;
    next.solo = solo;
    next.gain = gain;
    next.pan = pan;
    dispatch(Edits{TrackMix{lane, next}});
}
void Studio::toggleTrack(bool sound, int index, const QString& action) {
    if (!state || index < 0 || index >= (sound ? audioTracks : videoTracks))
        return;
    const auto& seq = state->view.sequence;
    const auto type = sound ? Lane::Audio : Lane::Video;
    auto t = sound ? seq.audio[index] : seq.video[index];
    if (action == "lock")
        return dispatch(Edits{Lock{type, !t.locked, index}});
    if (action == "mute")
        t.muted = !t.muted;
    else if (action == "solo")
        t.solo = !t.solo;
    else
        return;
    dispatch(Edits{TrackMix{index, t, type}});
}
} // namespace aureon::desktop

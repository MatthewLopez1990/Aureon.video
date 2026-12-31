#include "Clearing.hpp"
#include "Narrator.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace aureon::creative {
std::string writeClearing(const Clearing& c) {
    QJsonObject originals;
    for (const auto& [sound, source] : c.originals)
        originals.insert(QString::fromStdString(sound), QString::fromStdString(source));
    QJsonObject heard;
    for (const auto& [id, listened] : c.heard) {
        QJsonArray parts;
        for (const auto& part : listened.parts)
            parts.append(QJsonArray{part.first, part.end});
        heard.insert(QString::fromStdString(id), QJsonObject{{"parts", parts}, {"without", QString::fromStdString(listened.without)}});
    }
    return QJsonDocument(QJsonObject{{"originals", originals}, {"heard", heard}}).toJson(QJsonDocument::Compact).toStdString();
}
Clearing readClearing(const std::string& text) {
    const auto all = QJsonDocument::fromJson(QByteArray::fromStdString(text)).object();
    Clearing c;
    const auto originals = all["originals"].toObject();
    for (auto it = originals.begin(); it != originals.end(); ++it)
        c.originals.emplace(it.key().toStdString(), it.value().toString().toStdString());
    const auto heard = all["heard"].toObject();
    for (auto it = heard.begin(); it != heard.end(); ++it) {
        const auto listened = it.value().toObject();
        auto& [parts, without] = c.heard[it.key().toStdString()];
        without = listened["without"].toString().toStdString();
        for (const auto part : listened["parts"].toArray())
            parts.push_back({part[0].toInteger(), part[1].toInteger()});
    }
    return c;
}
std::map<Id, Id> recordingsBehind(const Clearing& c, const std::map<Id, Id>& voices) {
    auto behind = voices;
    for (const auto& [sound, source] : c.originals) {
        const auto voice = voices.find(source);
        behind.insert_or_assign(sound, voice == voices.end() ? source : voice->second);
    }
    return behind;
}
std::set<Id> clearedClips(const Sequence& seq, const Clearing& c) {
    std::set<Id> clips;
    for (const auto& clip : seq.clips)
        if (clip.sound && c.originals.contains(clip.audioSource().id))
            clips.insert(clip.id);
    return clips;
}
Sequence onlyClips(Sequence seq, const std::set<Id>& clips) {
    std::erase_if(seq.clips, [&](const Clip& clip) { return !clips.contains(clip.id); });
    return seq;
}
namespace {
// Whether a clip can be heard with music of its own.
bool mayHaveMusic(const Clip& clip, const Sequence& seq, const Clearing& known, const std::map<Id, Id>& made, const Library& library) {
    if (!clip.sound || !seq.audible(clip.sound->lane) || known.originals.contains(clip.audioSource().id))
        return false;
    if (clip.picture)
        return true; // A shot plays it as its own, whatever file it is in.
    const auto& source = clip.audioSource();
    const auto root = made.find(source.id);
    const auto file = root == made.end() ? library.end() : library.find(root->second);
    return !(file == library.end() ? source : file->second.source).audioOnly;
}
} // namespace
std::vector<Id> soundsToClear(const Sequence& seq, const Clearing& known, const std::map<Id, Id>& made, const Library& library) {
    std::set<Id> found;
    for (const auto& clip : seq.clips)
        if (!seq.locked(clip) && mayHaveMusic(clip, seq, known, made, library))
            found.insert(clip.audioSource().id);
    return {found.begin(), found.end()};
}
int lockedShots(const Sequence& seq, const Clearing& known, const std::map<Id, Id>& made, const Library& library) {
    return int(std::ranges::count_if(seq.clips, [&](const Clip& clip) { return seq.locked(clip) && mayHaveMusic(clip, seq, known, made, library); }));
}
std::vector<media::Moment> joined(std::vector<media::Moment> parts) {
    std::ranges::sort(parts, {}, &media::Moment::first);
    std::vector<media::Moment> whole;
    for (const auto& part : parts)
        if (!whole.empty() && part.first <= whole.back().end)
            whole.back().end = std::max(whole.back().end, part.end);
        else
            whole.push_back(part);
    return whole;
}
std::vector<media::Moment> partsToClear(const Sequence& seq, const Id& source, Sample length, const std::vector<media::Moment>& heard) {
    constexpr Sample shortest = 120 * sampleRate, room = 5 * sampleRate;
    std::vector<media::Moment> used;
    for (const auto& clip : seq.clips)
        if (clip.sound && clip.audioSource().id == source) {
            const auto at = [&](int frame) { return std::min(length, seq.rate.sampleAt(frame) * clip.effectiveAudioSpeed() / 100); };
            used.push_back({at(clip.sound->range.first), at(clip.sound->range.end)});
        }
    // Every part keeps some room around it, so a small trim later finds it done.
    std::vector<media::Moment> parts;
    for (const auto& part : used)
        parts.push_back(length <= shortest ? media::Moment{0, length} : media::Moment{std::max<Sample>(0, part.first - room), std::min(length, part.end + room)});
    parts = joined(std::move(parts));
    std::erase_if(parts, [&](const media::Moment& part) {
        return std::ranges::all_of(used, [&](const media::Moment& u) {
            return u.first >= part.end || part.first >= u.end ||
                   std::ranges::any_of(heard, [&](const media::Moment& h) { return h.first <= u.first && u.end <= h.end; });
        });
    });
    return parts;
}
Sequence withSounds(Sequence seq, const std::map<Id, Source>& nowForWas, const std::optional<std::set<Id>>& clips) {
    for (auto& clip : seq.clips)
        if (clip.sound && !seq.locked(clip) && (!clips || clips->contains(clip.id)))
            if (const auto now = nowForWas.find(clip.audioSource().id); now != nowForWas.end())
                playSound(clip, now->second);
    return seq;
}
Sequence withOwnMusic(Sequence seq, const Clearing& known, const Library& library) {
    for (auto& clip : seq.clips) {
        if (!clip.sound)
            continue;
        const auto original = known.originals.find(clip.audioSource().id);
        if (original == known.originals.end())
            continue;
        if (const auto file = library.find(original->second); file != library.end())
            playSound(clip, file->second.source);
    }
    return seq;
}
} // namespace aureon::creative

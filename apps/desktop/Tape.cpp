#include "Tape.hpp"
#include "Workspace.hpp"
#include "creative/LocalMedia.hpp"
#include "media/Codec.hpp"
#include "media/Music.hpp"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
using media::Moment;
using media::Work;

Tape::Tape(QString folder, Library library, media::PreviewMap open, media::Engine engine, Work work)
    : folder(std::move(folder)), library(std::move(library)), open(std::move(open)), engine(std::move(engine)), work(std::move(work)) {}
const media::PreviewPtr& Tape::opened(const Id& source) {
    auto& preview = open[source];
    if (!preview)
        preview = engine.open(folder, library.at(source), work);
    return preview;
}
const QByteArray& Tape::voice(const Id& source) {
    auto found = voices.find(source);
    if (found == voices.end())
        found = voices.emplace(source, media::liftVoice(sound(source), work)).first;
    return found->second;
}
MediaFile Tape::keep(const Id& source, const QByteArray& pcm, const QString& kind) {
    constexpr Sample spare = sampleRate / 4; // The new file is never shorter than the recording.
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage the new sound.");
    media::checkSpace(folder, pcm.size());
    static const QRegularExpression other("[^\\w\\s’'().-]"), made(" \\([^)]*(narrator|its music)\\)$");
    const auto name = QFileInfo(QString::fromStdString(library.at(source).name)).completeBaseName().remove(made);
    const auto path = stage.filePath(QString(name).replace(other, " ").simplified().left(80) + " (" + kind + ").wav");
    writeStereo(path, pcm + QByteArray(spare * 4, 0));
    auto file = engine.ingest(folder, path, Origin::Copy, {}, work).file;
    library.emplace(file.source.id, file);
    return file;
}

Cleared clearMusic(Tape& tape, const Sequence& cut, Clearing known, const std::map<Id, Id>& made, const Speech& speech, const Work& work) {
    const Work quiet{work.cancelled, {}};
    Cleared result{std::move(known), {}, {}, {}};
    result.locked = lockedShots(cut, result.known, made, tape.files());
    std::map<Id, std::vector<Moment>> waiting;
    Sample total = 0, done = 0;
    for (const auto& id : soundsToClear(cut, result.known, made, tape.files())) {
        auto& listened = result.known.heard[id];
        if (!listened.without.empty() && !tape.files().contains(listened.without))
            listened = {}; // Its file was deleted.
        const auto parts = partsToClear(cut, id, tape.sound(id).size() / 4, listened.parts);
        for (const auto& part : parts)
            total += part.size();
        if (!parts.empty())
            waiting.emplace(id, parts);
    }
    for (const auto& [id, parts] : waiting) {
        const auto& pcm = tape.sound(id);
        auto& listened = result.known.heard[id];
        auto clear = listened.without.empty() ? pcm : tape.sound(listened.without).first(pcm.size());
        bool found = false;
        for (const auto& part : parts) {
            Work step = quiet;
            if (work.progress)
                step.progress = [&](int percent) { work.progress(int((done * 100 + part.size() * percent) / total)); };
            const auto scene = pcm.mid(part.first * 4, part.size() * 4);
            const auto left = media::withoutMusic(scene, media::liftMusic(scene, step), quiet);
            done += part.size();
            if (left == scene)
                continue;
            found = true;
            clear.replace(part.first * 4, left.size(), left);
        }
        listened.parts.insert(listened.parts.end(), parts.begin(), parts.end());
        listened.parts = joined(std::move(listened.parts));
        if (!found)
            continue;
        const auto file = tape.keep(id, clear, "without its music");
        listened.without = file.source.id;
        result.known.originals.emplace(file.source.id, id);
        if (const auto said = speech.find(id); said != speech.end())
            result.words.emplace(file.source.id, said->second);
        result.incoming.push_back(file);
    }
    for (const auto& id : soundsToClear(cut, result.known, made, tape.files()))
        if (const auto& without = result.known.heard[id].without; !without.empty())
            result.now.emplace(id, tape.files().at(without).source);
    return result;
}
void keepSounds(Workspace& w, const std::vector<MediaFile>& files, const Clearing& known) {
    for (const auto& file : files)
        w.current().registerFile(file);
    w.current().put({{clearingKey, w.current().document(clearingKey).version, writeClearing(known)}});
}
} // namespace aureon::desktop

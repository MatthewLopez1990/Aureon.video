#include "Scoring.hpp"
#include "creative/Listener.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QRegularExpression>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
using media::Work;

std::optional<FilmScore> filmScore(const ProjectView& view, const QString& folder, const media::Engine& engine) {
    for (const auto& clip : view.sequence.clips) {
        const auto file = view.library.find(clip.source.id);
        if (clip.picture || file == view.library.end() || !file->second.name.ends_with(".wav"))
            continue;
        try {
            if (auto notes = scoreIn(engine.sourcePath(folder, file->second)))
                return FilmScore{clip, std::move(*notes)};
        } catch (const std::exception&) {
            // A missing file is reported where media is relinked.
        }
    }
    return {};
}
Sequence withoutScore(Sequence seq, const std::optional<FilmScore>& score) {
    if (score)
        std::erase_if(seq.clips, [&](const Clip& c) { return c.id == score->clip.id; });
    return seq;
}
Scoring scoringOf(const Sequence& seq, const Speech& speech, const media::PreviewMap& sources, const Book& book, bool pictures, const Work& work) {
    const auto footage = gather(seq, speech, sources, notesFrom(book), true, work);
    Assignment keep;
    keep.keepShots = true;
    const auto plan = localPlan(footage, keep, work);
    std::vector<Clip> shots;
    for (const auto& take : footage.takes)
        shots.push_back(take.clip);
    Scoring result{commissionFor(footage, plan, shots, seq, speech), pictures ? showFilm(footage, plan, shots, work) : QByteArray{}, {}, {}, {}};
    result.film.story = book.scriptText();
    return result;
}
Score compose(const Composer& who, const Scoring& s, const providers::Runtime& backend, const Work& work) {
    if (who.service.isEmpty())
        return s.performer == Performer::Service ? localBrief(s.film) : localScore(s.film, s.previous);
    const auto request = askForScore(who.service, who.binding, s.film, s.previous, s.frames, s.heard, s.performer);
    return readScore(backend.clients.run(request, backend.gate, work).output, s.film.seconds, s.performer);
}

std::vector<int> spareTracks(const Sequence& seq, const std::set<int>& busy) {
    std::vector<int> lanes;
    for (int i = 0; i < audioTracks; ++i)
        if (!busy.contains(i) && !seq.audio[i].locked)
            lanes.push_back(i);
    std::ranges::stable_sort(lanes, {}, [&](int i) { return !seq.audio[i].name.empty(); });
    return lanes;
}
void nameTrack(const Sequence& seq, int lane, const char* name, int color, Edits& edits) {
    if (seq.audio[lane].name.empty())
        edits.emplace_back(LabelTrack{Lane::Audio, lane, name, color});
}
Speech layScore(const QString& folder, const media::Engine& engine, const Sequence& cut, const Score& score, const QByteArray& pcm,
              const std::vector<std::pair<double, double>>& lines, const Clip* earlier, Edits& edits, std::vector<MediaFile>& incoming, const Work& work) {
    constexpr double loudness = -20; // LUFS where nobody speaks.
    std::set<int> busy;
    for (const auto& c : cut.clips)
        if (c.sound)
            busy.insert(c.sound->lane);
    int lane = earlier ? earlier->sound->lane : -1;
    if (lane < 0) {
        const auto lanes = spareTracks(cut, busy);
        ensure(!lanes.empty(), "Free an audio track for the score.");
        lane = lanes.front();
    } else {
        ensure(!cut.audio[lane].locked, "Unlock the score’s track first.");
        edits.emplace_back(Remove{earlier->id});
    }
    Track track = earlier ? cut.audio[lane] : Track{}; // A new score is always heard, even where the last one was muted.
    track.muted = false;
    track.solo = std::ranges::any_of(cut.audio, &Track::solo);
    edits.emplace_back(TrackMix{lane, track});
    const Work quiet{work.cancelled, {}};
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage the score.");
    auto title = score.title.isEmpty() ? QString("Score") : score.title;
    const auto path = stage.filePath(QString(title).replace(QRegularExpression("[^\\w\\s’'-]"), " ").simplified().left(60) + " (score).wav");
    saveScore(path, pcm, score);
    auto file = engine.ingest(folder, path, Origin::Copy, {}, quiet).file;
    auto clip = clipFrom(newId(), file.source, {0, std::min(cut.length(), file.source.available(cut.rate))}, 0, -1, lane);
    clip.label = title.toStdString();
    const double level = media::integratedLoudness(pcm, 0, pcm.size() / 4);
    clip.mix.gain = level < -60 ? 1 : std::clamp(std::pow(10, (loudness - level) / 20), .1, 4.);
    clip.mix.volume = underLines(lines, cut.rate, clip.sound->range.size());
    if (file.source.available(cut.rate) > cut.length() + qRound(cut.rate.fps() / 4)) // The cut is shorter than its music now.
        clip.mix.fadeOut = std::min(cut.length() / 3, qRound(1.5 * cut.rate.fps()));
    edits.emplace_back(Place{clip});
    nameTrack(cut, lane, "Score", 4, edits);
    incoming.push_back(file);
    return {{file.source.id, {}}};
}
Speech listenTo(Workspace& w, const QString& program, Speech known, const Work& work) {
    if (unheardSources(w.current().read().sequence, known).empty())
        return known;
    try {
        return w.hear({program.isEmpty() ? Listener::systemProgram() : program, {}, false}, false, work).speech;
    } catch (const std::exception&) {
        work.check();
        return known;
    }
}
Work stepOf(const Work& work, int from, int to) {
    Work step{work.cancelled, {}};
    if (work.progress)
        step.progress = [tell = work.progress, from, to](int percent) { tell(from + (to - from) * percent / 100); };
    return step;
}

} // namespace aureon::desktop

#include "Film.hpp"
#include "Scoring.hpp"
#include "Studio.hpp"
#include "creative/ClipReports.hpp"
#include "creative/LocalMedia.hpp"
#include "media/Codec.hpp"
#include "media/Music.hpp"
#include "media/Sound.hpp"
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace aureon::desktop {
namespace {
using media::ensure;
using media::PreviewMap;
using media::Work;

void soften(Sequence& seq, const PreviewMap& sources, Edits& edits) {
    for (auto& c : seq.clips) {
        if (!c.picture || !c.sound || !seq.audible(c.sound->lane))
            continue;
        ensure(!seq.audio[c.sound->lane].locked, "Unlock linked audio before leveling.");
        const auto& pcm = sources.at(c.audioSource().id)->pcm;
        const auto span = c.sound->range;
        const int audioSpeed = c.effectiveAudioSpeed();
        const auto first = seq.rate.sampleAt(span.first) * audioSpeed / 100;
        const auto end = seq.rate.sampleAt(span.end) * audioSpeed / 100;
        if (c.mix.gain == 1 && c.mix.volume.empty()) {
            double clipGain = c.mix.gain;
            const auto keys = media::planClipLeveling(pcm, first, end, seq.rate, audioSpeed, clipGain, -16.0);
            c.mix.gain = std::clamp(std::round(clipGain * 100.0) / 100.0, 0.1, 4.0);
            c.mix.volume = keys;
        }
        const auto edge = std::min(span.size() / 3, std::max(1, qRound(.055 * seq.rate.fps())));
        if (!c.mix.fadeIn && !c.mix.fadeOut)
            c.mix.fadeIn = c.mix.fadeOut = edge;
        edits.emplace_back(AdjustSound{c.id, c.mix});
    }
}
void splitTracks(const QString& folder, const media::Engine& engine, Sequence& seq,
                 const PreviewMap& sources, Command& command, bool muteMusic, const Work& work) {
    auto& edits = std::get<Draft>(command.operation).edits;
    std::set<int> busy, cuts;
    for (const auto& c : seq.clips) {
        if (!c.sound)
            continue;
        if (!c.picture || !seq.audible(c.sound->lane)) {
            busy.insert(c.sound->lane);
            continue;
        }
        ensure(!seq.video[c.picture->lane].locked && !seq.audio[c.sound->lane].locked,
               "Unlock linked picture and audio tracks before separating.");
        cuts.insert(c.sound->at);
        cuts.insert(c.sound->end());
        auto detached = newId();
        edits.emplace_back(SeparateAudio{c.id, detached});
        edits.emplace_back(Remove{detached});
    }
    ensure(!cuts.empty(),
           "No audible video sound to split. Unmute a linked track or add a video with sound.");
    const auto lanes = spareTracks(seq, busy);
    ensure(lanes.size() >= 2, "Free two unlocked audio tracks for Effects and Music. Existing "
                              "sound-only tracks stay in place.");
    const auto originalCount = seq.clips.size();
    std::erase_if(seq.clips,
                  [&](const Clip& c) { return !c.picture || !c.sound || !seq.audible(c.sound->lane); });
    ensure(originalCount + 2 * (cuts.size() - 1) <= maxClips,
           "Too many cuts to separate. Shorten the sequence.");
    media::checkSpace(folder, seq.rate.sampleAt(seq.length()) * 12);
    const Work quiet{work.cancelled, {}};
    seq.limiter = false;
    auto pcm = media::mixSamples(seq, [&](const Id& id) { return sources.at(id)->pcm; }, quiet);
    ensure(!pcm.isEmpty(), "There is no linked sound to separate.");
    auto stems = media::splitMusic(pcm, work);
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage separated audio.");
    // The rendered lanes already include trim, speed, clip automation and track gain.
    // Slice them at the original cut points without moving either sample boundary.
    const bool solo = std::ranges::any_of(seq.audio, &Track::solo);
    for (int i = 0; i < 2; ++i) {
        work.check();
        const auto* name = i ? "Music" : "Effects";
        auto path = stage.filePath(QString(name) + ".wav");
        creative::writeStereo(path, i ? stems.music : stems.effects);
        auto file = engine.ingest(folder, path, Origin::Copy, {}, quiet).file;
        Track track;
        track.solo = solo;
        track.muted = i && muteMusic;
        edits.emplace_back(TrackMix{lanes[i], track});
        int previous = *cuts.begin();
        for (auto end : cuts) {
            if (end == previous)
                continue;
            auto clip = clipFrom(newId(), file.source, {previous, end}, previous, -1, lanes[i]);
            clip.label = name;
            edits.emplace_back(Place{clip});
            previous = end;
        }
        nameTrack(seq, lanes[i], name, i ? 4 : 5, edits);
        command.incoming.push_back(std::move(file));
    }
}
} // namespace
void Studio::matchCut(bool color, bool separate, bool smooth, bool muteMusic, bool score) {
    if (!ready() || readOnly() || busy())
        return;
    const auto& view = state->view;
    auto command =
        view.command(Draft{newId(), "Matched cut " + std::to_string(view.sequences.size()), {}});
    run("Matching shots and sound", true,
        [this, color, separate, smooth, muteMusic, score, command = std::move(command),
         seq = view.sequence, sources = state->sources, speech = state->speech, book = production->currentBook(),
         engine = mediaEngine()](Workspace& w, const Work& work) mutable {
            auto& edits = std::get<Draft>(command.operation).edits;
            if (color) {
                const auto colorEdits = creative::matchSequenceColor(seq, sources, work);
                edits.insert(edits.end(), colorEdits.begin(), colorEdits.end());
            }
            if (smooth)
                soften(seq, sources, edits);
            if (separate)
                splitTracks(w.current().folder(), engine, seq, sources, command, muteMusic || score,
                            work);
            Speech quiet;
            if (score) {
                // The cut as it now stands, so the score takes a track nothing else uses.
                const auto cut = edits.empty() ? w.current().read().sequence : applyEdits(w.current().read().sequence, edits);
                const auto film = scoringOf(cut, speech, sources, book, false, work);
                const auto music = creative::localScore(film.film);
                quiet = layScore(w.current().folder(), engine, cut, music, creative::playScore(music, film.film.seconds, Work{work.cancelled, {}}), film.film.lines, nullptr, edits,
                         command.incoming, work);
            }
            ensure(
                !edits.empty(),
                "Choose at least two different V1 shots for color matching or enable sound processing.");
            work.check();
            auto next = w.edit(command, {});
            if (!quiet.empty())
                next = w.keepSpeech(quiet, {});
            return [this, next = std::move(next), separate]() mutable {
                publish(std::move(next));
                emit notice(separate ? "New cut ready. Adjust Effects and Music in the mixer."
                                     : "Matched cut ready. Your earlier version remains in the bin.");
            };
        });
}
} // namespace aureon::desktop

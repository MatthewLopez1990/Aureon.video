#include "Studio.hpp"
#include "creative/CutPlan.hpp"
#include "creative/LocalMedia.hpp"
#include "media/Codec.hpp"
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
// A sparse eight-bar phrase with overlapping releases. Run one clock for the
// whole cut, rather than restarting the melody on every new picture.
QByteArray softKeys(Sample samples, const Work& work) {
    constexpr int beat = 36000; // 80 bpm
    constexpr int chords[][4] = {{38, 57, 62, 66}, {35, 54, 59, 62}, {31, 55, 59, 64}, {33, 52, 57, 61},
                                 {38, 54, 57, 64}, {35, 54, 59, 66}, {31, 50, 59, 62}, {33, 52, 57, 62}};
    constexpr int tune[][3] = {{69, 74, 76}, {78, 76, 74}, {71, 0, 69},  {73, 71, 0},
                               {69, 66, 64}, {66, 69, 74}, {71, 69, 66}, {64, 0, 62}};
    QByteArray pcm(samples * 4, 0);
    auto note = [&](int key, Sample start, double level, double pan) {
        if (!key || start >= samples)
            return;
        const double hz = 440 * std::exp2((key - 69) / 12.);
        const auto frames = std::min<Sample>(samples - start, sampleRate * 5);
        for (Sample i = 0; i < frames; ++i) {
            if ((i & 8191) == 0)
                work.check();
            double t = double(i) / sampleRate;
            double phase = 2 * std::numbers::pi * hz * t;
            const double envelope = (1 - std::exp(-t * 50)) * std::exp(-t * (key < 50 ? .9 : 1.6)) *
                                    std::min(1., (frames - i - 1) / double(sampleRate));
            const double harmonic = .24 * std::exp(-2 * t) * std::sin(2.003 * phase);
            for (int ch = 0; ch < 2; ++ch) {
                const double voice =
                    std::sin(phase) + .28 * std::sin(phase * (ch ? 1.001 : .999)) + harmonic;
                auto* at = pcm.data() + 4 * (start + i) + ch * 2;
                const int value = qFromLittleEndian<qint16>(at) +
                                  qRound(voice * level * envelope * (1 + (ch ? pan : -pan)));
                qToLittleEndian(qint16(std::clamp(value, -32768, 32767)), at);
            }
        }
    };
    for (int bar = 0; Sample(bar) * 4 * beat < samples; ++bar) {
        const auto first = Sample(bar) * 4 * beat;
        for (int k = 0; k < 4; ++k)
            note(chords[bar % 8][k], first + k * beat / 2, k == 0 ? 1850 : 1250, (k - 1.5) * .09);
        for (int k = 0; k < 3; ++k)
            note(tune[bar % 8][k], first + beat * (k + 1), k == 0 ? 2050 : 1550, .13);
    }
    return pcm;
}
// Empty, unlocked audio tracks. One the editor named is theirs, so it comes after the rest.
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
void addScore(const QString& folder, const media::Engine& engine, const Sequence& seq, Command& command,
              const Work& work) {
    auto& edits = std::get<Draft>(command.operation).edits;
    const auto prepared = edits.empty() ? seq : applyEdits(seq, edits);
    std::set<int> busy;
    for (const auto& c : prepared.clips)
        if (c.sound)
            busy.insert(c.sound->lane);
    const auto lanes = spareTracks(prepared, busy);
    ensure(!lanes.empty(), "Free an audio track for the score.");
    const int lane = lanes.front();
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage the score.");
    const auto path = stage.filePath("Soft keys.wav");
    creative::writeStereo(path, softKeys(seq.rate.sampleAt(seq.length()), work));
    auto file = engine.ingest(folder, path, Origin::Copy, {}, Work{work.cancelled, {}}).file;
    auto clip = clipFrom(newId(), file.source, {0, seq.length()}, 0, -1, lane);
    clip.label = "Soft keys";
    clip.mix.fadeOut = std::min(seq.length() / 2, qRound(seq.rate.fps() * 1.8));
    Track track;
    track.solo = std::ranges::any_of(prepared.audio, &Track::solo);
    edits.emplace_back(TrackMix{lane, track});
    edits.emplace_back(Place{clip});
    nameTrack(prepared, lane, "Score", 4, edits);
    command.incoming.push_back(std::move(file));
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
    auto stems = media::splitSound(pcm, work);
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
         seq = view.sequence, sources = state->sources,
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
            if (score)
                addScore(w.current().folder(), engine, w.current().read().sequence, command, work);
            ensure(
                !edits.empty(),
                "Choose at least two different V1 shots for color matching or enable sound processing.");
            work.check();
            auto next = w.edit(command, {});
            return [this, next = std::move(next), separate]() mutable {
                publish(std::move(next));
                emit notice(separate ? "New cut ready. Adjust Effects and Music in the mixer."
                                     : "Matched cut ready. Your earlier version remains in the bin.");
            };
        });
}
} // namespace aureon::desktop

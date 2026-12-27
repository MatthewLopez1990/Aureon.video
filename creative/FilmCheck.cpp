#include "FilmCheck.hpp"
#include "Book.hpp"
#include "ShotFix.hpp"
#include "media/Sound.hpp"
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>

namespace aureon::creative {
namespace {
QString length(int frames, Rate rate) {
    return frames < rate.fps() / 2 ? QString("%1 frame%2").arg(frames).arg(frames == 1 ? "" : "s")
                                   : QString::number(frames / rate.fps(), 'f', 1) + " s";
}
QString frameCount(int frames) {
    return QString("%1 frame%2").arg(frames).arg(frames == 1 ? "" : "s");
}
QString shots(int count) {
    return QString("%1 shot%2").arg(count).arg(count == 1 ? "" : "s");
}
// Locked tracks, neighbors in the way and missing footage all refuse an edit. Trying it finds out.
void offer(Finding& finding, const Sequence& cut, QString label, Edit edit) {
    try {
        (void)applyEdits(cut, {edit});
        finding.fix = Fix{std::move(label), std::move(edit)};
    } catch (const std::exception&) {
        finding.fix.reset();
    }
}
bool shows(const Sequence& cut, const Clip& clip) {
    return clip.picture && cut.visible(clip.picture->lane);
}
bool sounds(const Sequence& cut, const Clip& clip) {
    return clip.sound && cut.audible(clip.sound->lane);
}
Span placed(const Part& part) {
    return {part.at, part.end()};
}
int shared(Span a, Span b) {
    return std::min(a.end, b.end) - std::max(a.first, b.first);
}
// Bring everything after an empty stretch forward. Any picture in it, even a hidden one, forbids that.
void offerClosing(Finding& finding, const Sequence& cut) {
    const Span gap{finding.at, finding.at + finding.frames};
    bool before = false, after = false;
    CutTime close{{gap}, "closed", {}};
    for (const auto& clip : cut.clips) {
        if (!clip.picture) {
            close.continuous.push_back(clip.id);
            continue;
        }
        if (shared(placed(*clip.picture), gap) > 0)
            return;
        before |= clip.picture->end() == gap.first;
        after |= clip.picture->at == gap.end;
    }
    if (before && after)
        offer(finding, cut, "Close gap", close);
}
} // namespace
QList<Finding> checkPicture(const Sequence& cut) {
    QList<Finding> found;
    std::vector<Span> covered;
    bool pictures = false;
    for (const auto& clip : cut.clips) {
        if (!clip.picture || !cut.visible(clip.picture->lane))
            continue;
        pictures = true;
        const Span at{clip.picture->at, clip.picture->end()};
        covered.push_back(at);
        if (at.size() < cut.rate.fps() / 8) {
            found.append({Finding::Kind::Blink, at.first, at.size(), clip.id,
                          "A shot lasts only " + length(at.size(), cut.rate),
                          "This is often left over from a cut. Delete or lengthen it."});
            offer(found.last(), cut, "Delete", Remove{clip.id, true});
        }
    }
    if (!pictures)
        return {};
    // A title over nothing is a choice, not a mistake.
    for (const auto& layer : cut.layers)
        covered.push_back(layer.span);
    std::ranges::sort(covered, {}, &Span::first);
    const auto gap = [&](int first, int end) {
        if (end <= first)
            return;
        found.append({Finding::Kind::Black,
                      first,
                      end - first,
                      {},
                      length(end - first, cut.rate) + (end == cut.length() ? " of black at the end"
                                                       : first == 0        ? " of black at the start"
                                                                           : " of black between shots"),
                      "Close the gap, or leave it if you want a pause."});
        offerClosing(found.last(), cut);
    };
    int reached = 0;
    for (const auto& span : covered) {
        gap(reached, span.first);
        reached = std::max(reached, span.end);
    }
    gap(reached, cut.length());
    std::ranges::stable_sort(found, {}, &Finding::at);
    return found;
}
namespace {
// Pictures or sounds on each track, in order.
std::vector<std::vector<const Clip*>> rows(const Sequence& cut, std::optional<Part> Clip::* part) {
    std::vector<std::vector<const Clip*>> result(std::max(cut.video.size(), cut.audio.size()));
    for (const auto& clip : cut.clips)
        if (clip.*part)
            result.at(size_t((clip.*part)->lane)).push_back(&clip);
    for (auto& row : result)
        std::ranges::sort(row, {}, [part](const Clip* clip) { return (clip->*part)->at; });
    return result;
}
std::optional<Finding> repeated(const Sequence& cut, const Clip& clip) {
    const auto* prior = cut.before(clip);
    if (!prior || clip.dissolve || prior->source.id != clip.source.id || prior->speed != clip.speed)
        return {};
    const auto &last = prior->picture->range, &next = clip.picture->range;
    const int again = last.end - next.first;
    // Starting over is a loop, and more than a second is a replay.
    if (again <= 0 || again > cut.rate.fps() || again >= next.size() || next.first <= last.first)
        return {};
    Finding found{
        Finding::Kind::Repeat,
        clip.picture->at,
        again,
        clip.id,
        frameCount(again) + (again == 1 ? " plays" : " play") + " twice across this cut",
        "The second shot starts before the first one ended. Trim its start for a smooth join."};
    offer(found, cut, "Trim repeat", Trim{clip.id, {next.first + again, next.end}, true});
    return found;
}
// For a moment, a hole between two pictures shows what lies on a lower track.
std::optional<Finding> peeking(const Sequence& cut, const Clip& before, const Clip& after) {
    const Span hole{before.picture->end(), after.picture->at};
    if (hole.size() <= 0 || hole.size() >= cut.rate.fps() / 8)
        return {};
    bool below = false;
    for (const auto& clip : cut.clips) {
        if (!shows(cut, clip) || shared(placed(*clip.picture), hole) <= 0)
            continue;
        if (clip.picture->lane > before.picture->lane)
            return {};
        below = true;
    }
    if (!below)
        return {}; // Black, which has its own line.
    Finding found{Finding::Kind::Beneath,
                  hole.first,
                  hole.size(),
                  before.id,
                  "The picture underneath shows for " + frameCount(hole.size()),
                  "Two shots on an upper track do not quite touch. Lengthen one of them."};
    auto longer = *before.picture, earlier = *after.picture;
    longer.range.end += hole.size();
    earlier.range.first -= hole.size();
    earlier.at = hole.first;
    offer(found, cut, "Fill hole", PictureRange{before.id, longer});
    if (!found.fix) {
        found.clip = after.id;
        offer(found, cut, "Fill hole", PictureRange{after.id, earlier});
    }
    return found;
}
// Sound that no longer lies where it was recorded against the picture of the same file.
std::optional<Finding> slipped(const Sequence& cut, const Clip& clip) {
    if (!sounds(cut, clip))
        return {};
    const auto& sound = *clip.sound;
    int slip = 0;
    for (const auto& seen : cut.clips) {
        if (!shows(cut, seen) || seen.source.id != clip.audioSource().id ||
            seen.speed != clip.effectiveAudioSpeed() ||
            shared(placed(*seen.picture), placed(sound)) <= 0)
            continue;
        const int off = sound.at - sound.range.first - (seen.picture->at - seen.picture->range.first);
        if (!off)
            return {};
        if (!slip || std::abs(off) < std::abs(slip))
            slip = off;
    }
    // One frame goes unnoticed, and half a second is no accident.
    if (std::abs(slip) < 2 || std::abs(slip) > cut.rate.fps() / 2)
        return {};
    Finding found{Finding::Kind::Sync,
                  sound.at,
                  std::abs(slip),
                  clip.id,
                  QString("The sound runs %1 %2 the picture")
                      .arg(frameCount(std::abs(slip)), slip > 0 ? "behind" : "ahead of"),
                  "Put it back in step, or leave it if you moved it on purpose."};
    offer(found, cut, "Sync sound", SoundRange{clip.id, Part{sound.range, sound.at - slip, sound.lane}});
    return found;
}
std::optional<Finding> emptyDissolve(const Sequence& cut, const Clip& clip) {
    if (!clip.dissolve || cut.before(clip))
        return {};
    Finding found{
        Finding::Kind::Dissolve,
        clip.picture->at,
        clip.dissolve,
        clip.id,
        "A dissolve here does nothing",
        "No shot ends where this one starts. Move the shots together, or remove the dissolve."};
    offer(found, cut, "Remove", Dissolve{clip.id, 0});
    return found;
}
std::optional<Finding> checkTitle(const GraphicLayer& layer, int end, Rate rate) {
    const bool text = layer.kind == GraphicLayer::Text;
    const auto words = QString::fromStdString(layer.content).simplified();
    const auto name = text ? "The title “" + (words.size() > 32 ? words.left(30) + "…" : words) + "”"
                           : QString("A graphic");
    if (layer.span.first >= end)
        return Finding{
            Finding::Kind::Unseen,
            end - 1,
            layer.span.size(),
            {},
            name + " starts after the film ends",
            "It will not be in the exported movie. Move it earlier or lengthen the last shot."};
    if (layer.span.end - end > rate.fps() / 4)
        return Finding{Finding::Kind::Unseen,
                       layer.span.first,
                       layer.span.end - end,
                       {},
                       name + " is cut off by the end of the film",
                       "Its last " + length(layer.span.end - end, rate) +
                           " will not be in the exported movie."};
    // Subtitles top out at about 20 letters a second. Beyond 25, nobody finishes.
    const double seconds = layer.span.size() / rate.fps();
    if (text && words.size() > 25 * seconds)
        return Finding{Finding::Kind::Hurried,
                       layer.span.first,
                       layer.span.size(),
                       {},
                       name + " is too short to read",
                       QString("It shows for %1 s. Give it at least %2 s.")
                           .arg(seconds, 0, 'f', 1)
                           .arg(std::max(1., std::ceil(double(words.size()) / 2) / 10), 0, 'f', 1)};
    return {};
}
// Solo is for listening closely. Left on, it takes everything else out of the export.
std::optional<Finding> soloed(const Sequence& cut, Lane type) {
    const auto check = [&](const auto& tracks, auto part, QString letter,
                           QString lost) -> std::optional<Finding> {
        const auto solo = std::ranges::find(tracks, true, &Track::solo);
        if (solo == tracks.end())
            return {};
        int count = 0;
        const Clip* first = nullptr;
        for (const auto& clip : cut.clips) {
            if (!(clip.*part))
                continue;
            const auto& track = tracks.at(size_t((clip.*part)->lane));
            if (track.solo || track.muted)
                continue;
            ++count;
            if (!first || (clip.*part)->at < (first->*part)->at)
                first = &clip;
        }
        if (!first)
            return {};
        const int lane = int(solo - tracks.begin());
        const auto name =
            solo->name.empty() ? letter + QString::number(lane + 1) : QString::fromStdString(solo->name);
        Finding found{Finding::Kind::Solo,
                      (first->*part)->at,
                      (first->*part)->range.size(),
                      first->id,
                      QString("Solo is on for %1, so %2 clip%3 on other tracks %4")
                          .arg(name)
                          .arg(count)
                          .arg(count == 1 ? "" : "s", lost),
                      "The export leaves them out too. Turn solo off to bring them back."};
        auto track = *solo;
        track.solo = false;
        offer(found, cut, "Turn off solo", TrackMix{lane, track, type});
        return found;
    };
    return type == Lane::Audio ? check(cut.audio, &Clip::sound, "A", "cannot be heard")
                               : check(cut.video, &Clip::picture, "V", "cannot be seen");
}
void add(QList<Finding>& found, std::optional<Finding> finding) {
    if (finding)
        found.append(std::move(*finding));
}
void inOrder(QList<Finding>& found) {
    std::ranges::stable_sort(found, {}, &Finding::at);
}
} // namespace
QList<Finding> checkTimeline(const Sequence& cut) {
    QList<Finding> found;
    for (const auto& clip : cut.clips) {
        add(found, slipped(cut, clip));
        if (!shows(cut, clip))
            continue;
        add(found, repeated(cut, clip));
        add(found, emptyDissolve(cut, clip));
    }
    for (const auto& row : rows(cut, &Clip::picture))
        for (size_t i = 1; i < row.size(); ++i)
            if (shows(cut, *row[i]))
                add(found, peeking(cut, *row[i - 1], *row[i]));
    if (const int end = cut.length())
        for (const auto& layer : cut.layers)
            add(found, checkTitle(layer, end, cut.rate));
    add(found, soloed(cut, Lane::Video));
    add(found, soloed(cut, Lane::Audio));
    inOrder(found);
    return found;
}
namespace {
// Two speakers in one number: how loud each one is, and whether they push together.
struct Speakers {
    double left = 0, right = 0, both = 0;
};
Speakers speakersOf(const QByteArray& mix) {
    Speakers sum;
    const Sample total = mix.size() / 4;
    for (Sample i = 0; i < total; ++i) {
        const double left = qFromLittleEndian<qint16>(mix.constData() + 4 * i) / 32768.;
        const double right = qFromLittleEndian<qint16>(mix.constData() + 4 * i + 2) / 32768.;
        sum.left += left * left;
        sum.right += right * right;
        sum.both += left * right;
    }
    return {sum.left / double(total), sum.right / double(total), sum.both / double(total)};
}
// A phone plays both sides through one speaker, and most people watch on a phone.
std::optional<Finding> checkSpeakers(const QByteArray& mix) {
    const auto [left, right, both] = speakersOf(mix);
    const double loud = std::max(left, right), soft = std::min(left, right);
    if (loud < 1e-5) // −50 dB
        return {};
    if (soft < loud * 1e-4)
        return Finding{
            Finding::Kind::OneSided,
            0,
            0,
            {},
            QString("Only the %1 speaker has sound").arg(left > right ? "left" : "right"),
            "Headphones will sound broken. Check Pan in the mixer, or use a recording with both sides."};
    if (both < -.6 * std::sqrt(left * right))
        return Finding{
            Finding::Kind::Phase,
            0,
            0,
            {},
            "The sound fades away on a phone",
            "The left and right sides cancel out when one speaker plays both. Replace or remake the "
            "widest sound, often music."};
    return {};
}
} // namespace
QList<Finding> checkSound(const QByteArray& mix, Rate rate) {
    const Sample total = mix.size() / 4;
    QList<Finding> found;
    if (!total)
        return found;
    // Three samples in a row at the limit is a flattened wave. Hits close together sound like one.
    int places = 0;
    Sample first = -1, last = -sampleRate;
    for (int channel = 0; channel < 2; ++channel) {
        int run = 0;
        Sample previous = -sampleRate;
        int here = 0;
        for (Sample i = 0; i < total; ++i) {
            const int value = qFromLittleEndian<qint16>(mix.constData() + 4 * i + 2 * channel);
            run = std::abs(value) >= 32766 ? run + 1 : 0;
            if (run != 3)
                continue;
            here += i - previous > sampleRate / 2;
            previous = i;
            if (first < 0 || i < first)
                first = i;
            last = std::max(last, i);
        }
        places = std::max(places, here);
    }
    if (places)
        found.append({Finding::Kind::Clipping, rate.frameAt(first), rate.frameAt(last) - rate.frameAt(first) + 1,
                      {},
                      places == 1 ? QString("The sound distorts at its loudest moment")
                                  : QString("The sound distorts in %1 places").arg(places),
                      "Turn on the mix limiter in Sound, or lower the loudest clip."});
    const double loudness = media::integratedLoudness(mix, 0, total);
    if (loudness > -70 && (loudness > -11 || loudness < -21))
        found.append({Finding::Kind::Loudness, 0, 0, {},
                      QString("The mix is %1 at %2 LUFS")
                          .arg(loudness > -14 ? "loud" : "quiet")
                          .arg(QString::number(loudness, 'f', 1).replace('-', QChar(0x2212))),
                      loudness > -14
                          ? "YouTube plays sound at about −14 LUFS and will turn this down."
                          : "Most online video plays at about −14 LUFS, so this will sound soft next to it."});
    add(found, checkSpeakers(mix));
    return found;
}
std::optional<Finding> checkMotion(const Clip& clip, Rate rate, QList<media::Glitch> glitches) {
    // Animation and converted footage hold frames all the time. That is their look, not a fault.
    const auto held = std::ranges::count(glitches, media::GlitchKind::Repeat, &media::Glitch::kind);
    if (clip.picture && held > clip.picture->range.size() / rate.fps())
        glitches.removeIf([](const auto& glitch) { return glitch.kind == media::GlitchKind::Repeat; });
    if (glitches.isEmpty())
        return {};
    const auto& first = glitches.first();
    return Finding{Finding::Kind::Motion, timelineFrame(clip, rate, first.first), first.count, clip.id,
                   glitches.size() == 1 ? describe(first)
                                        : QString("Motion breaks in %1 places").arg(glitches.size()),
                   "Smooth it for free with Fix shot."};
}
namespace {
// The mix around one edit.
struct Around {
    const QByteArray& mix;
    Rate rate;
    Sample size() const { return mix.size() / 4; }
    int value(Sample at, int channel) const {
        return at < 0 || at >= size()
                   ? 0
                   : qFromLittleEndian<qint16>(mix.constData() + 4 * at + 2 * channel);
    }
    int step(Sample at, int channel) const {
        return std::abs(value(at, channel) - value(at - 1, channel));
    }
    // Loud enough that everybody hears it stop: −30 dB over a twentieth of a second.
    bool loud(Sample first) const {
        constexpr int length = sampleRate / 20;
        double sum = 0;
        for (Sample i = first; i < first + length; ++i)
            sum += std::pow(value(i, 0), 2) + std::pow(value(i, 1), 2);
        return std::sqrt(sum / (2 * length)) > 1036;
    }
    bool loudBefore(int frame) const { return loud(rate.sampleAt(frame) - sampleRate / 20); }
    bool loudAfter(int frame) const { return loud(rate.sampleAt(frame)); }
    // A jump in the wave far beyond anything the sound does by itself nearby.
    bool clicks(int frame) const {
        constexpr int reach = sampleRate / 200;
        const Sample at = rate.sampleAt(frame);
        for (int channel = 0; channel < 2; ++channel) {
            int usual = 0;
            for (Sample i = at - reach; i <= at + reach; ++i)
                if (std::abs(i - at) > 1)
                    usual = std::max(usual, step(i, channel));
            if (step(at, channel) > std::max(2000, 4 * usual))
                return true;
        }
        return false;
    }
};
// Stretches where some clip can be heard, with the silence between them closed up to nothing.
std::vector<Span> heardIn(const Sequence& cut) {
    std::vector<Span> all, joined;
    for (const auto& clip : cut.clips)
        if (sounds(cut, clip))
            all.push_back(placed(*clip.sound));
    std::ranges::sort(all, {}, &Span::first);
    for (const auto& span : all) {
        if (joined.empty() || span.first > joined.back().end)
            joined.push_back(span);
        else
            joined.back().end = std::max(joined.back().end, span.end);
    }
    return joined;
}
Finding dropout(const Sequence& cut, const Clip& clip, Span hole) {
    Finding found{
        Finding::Kind::Dropout,
        hole.first,
        hole.size(),
        clip.id,
        "The sound drops out for " + length(hole.size(), cut.rate),
        "Even a quiet place has some sound. Carry a neighboring sound across, or put room tone here."};
    auto longer = *clip.sound;
    longer.range.end += hole.size();
    offer(found, cut, "Extend sound", SoundRange{clip.id, longer});
    return found;
}
Finding cutoff(const Sequence& cut, const Clip& clip) {
    Finding found{Finding::Kind::Cutoff,
                  clip.sound->end() - 1,
                  1,
                  clip.id,
                  "The sound stops dead",
                  "A short fade makes it end instead of break off."};
    auto mix = clip.mix;
    mix.fadeOut = std::min(int(std::lround(cut.rate.fps() / 2)), clip.sound->range.size() - mix.fadeIn);
    offer(found, cut, "Fade out", AdjustSound{clip.id, mix});
    return found;
}
void offerSmoothing(Finding& found, const Sequence& cut, const Clip& clip) {
    auto mix = clip.mix;
    if (clip.sound->at == found.at && cut.audioBefore(clip)) {
        // Only a crossfade that finds spare sound. Any other would trim the clips and move the cut.
        for (const int frames : {2, 1}) {
            const auto plan = planTransition(cut, {}, clip.id, false, true, frames);
            if (plan.ok && !plan.trimmedFrames && plan.edits.size() == 1)
                return offer(found, cut, "Smooth cut", plan.edits.front());
        }
        return;
    }
    (clip.sound->at == found.at ? mix.fadeIn : mix.fadeOut) = 1;
    offer(found, cut, "Smooth cut", AdjustSound{clip.id, mix});
}
} // namespace
QList<Finding> checkSoundEdits(const Sequence& cut, const QByteArray& mix) {
    QList<Finding> found;
    const Around around{mix, cut.rate};
    std::set<int> known;
    const auto stretches = heardIn(cut);
    for (size_t i = 0; i < stretches.size(); ++i) {
        const int end = stretches[i].end;
        const auto last = std::ranges::find_if(cut.clips, [&](const Clip& clip) {
            return sounds(cut, clip) && clip.sound->end() == end && !clip.mix.fadeOut;
        });
        if (last == cut.clips.end() || !around.loudBefore(end))
            continue;
        const Span hole{end, i + 1 < stretches.size() ? stretches[i + 1].first : maxFrames};
        const bool brief = hole.size() <= cut.rate.fps() && around.loudAfter(hole.end);
        found.append(brief ? dropout(cut, *last, hole) : cutoff(cut, *last));
        known.insert(end);
        if (brief)
            known.insert(hole.end);
    }
    // A clip that starts here is the one to open, so it gets the first look.
    for (const bool start : {true, false})
        for (const auto& clip : cut.clips) {
            if (!sounds(cut, clip))
                continue;
            const int at = start ? clip.sound->at : clip.sound->end();
            if (!at || known.contains(at) || !around.clicks(at))
                continue;
            known.insert(at);
            found.append({Finding::Kind::Click, at, 1, clip.id, "The sound clicks at this edit",
                          "The wave jumps where one sound meets the next. A tiny crossfade hides it."});
            offerSmoothing(found.last(), cut, clip);
        }
    inOrder(found);
    return found;
}
std::optional<double> clipLoudness(const Clip& clip, Rate rate, const QByteArray& source) {
    const auto& mix = clip.mix;
    const bool shaped = !mix.volume.empty() || mix.reduceNoise || mix.eq != Mix{}.eq || mix.gain <= 0;
    if (!clip.sound || shaped || clip.sound->range.size() < rate.fps())
        return {};
    const auto sample = [&](int frame) {
        return std::min<Sample>(source.size() / 4,
                                rate.sampleAt(frame) * clip.effectiveAudioSpeed() / 100);
    };
    const Sample first = sample(clip.sound->range.first), end = sample(clip.sound->range.end);
    if (end - first < sampleRate / 2)
        return {};
    return media::integratedLoudness(source, first, end) + 20 * std::log10(mix.gain);
}
QList<Finding> checkLevels(const Sequence& cut, const std::map<Id, double>& loudness) {
    constexpr double quietest = -50, apart = 10;
    QList<Finding> found;
    for (const auto& row : rows(cut, &Clip::sound))
        for (size_t i = 1; i < row.size(); ++i) {
            const auto &prior = *row[i - 1], &clip = *row[i];
            const auto before = loudness.find(prior.id), after = loudness.find(clip.id);
            if (before == loudness.end() || after == loudness.end() || !sounds(cut, clip) ||
                clip.sound->at - prior.sound->end() > cut.rate.fps() ||
                std::min(before->second, after->second) < quietest)
                continue;
            const double change = after->second - before->second;
            if (std::abs(change) < apart)
                continue;
            found.append({Finding::Kind::Jump, clip.sound->at, clip.sound->range.size(), clip.id,
                          QString("This sound is %1 dB %2 than the one before")
                              .arg(std::lround(std::abs(change)))
                              .arg(change > 0 ? "louder" : "quieter"),
                          "Match them, or leave it if the contrast is meant."});
            auto mix = clip.mix;
            mix.gain = std::round(mix.gain * std::pow(10, -change / 20) * 100) / 100;
            if (mix.gain > 0)
                offer(found.last(), cut, "Match level", AdjustSound{clip.id, mix});
        }
    inOrder(found);
    return found;
}

namespace {
// How much of the film a picture covers before it is moved, as a share of the frame.
struct Cover {
    double width = 1, height = 1;
    double bar() const { return (1 - std::min(width, height)) / 2; }
};
Cover coverOf(const MediaFile& file, QSize canvas, bool fill) {
    const auto size = QSizeF(file.width, file.height)
                          .scaled(canvas, fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    return {size.width() / canvas.width(), size.height() / canvas.height()};
}
// What stays empty at the left, right, top and bottom.
std::array<double, 4> uncovered(const Cover& cover, const Motion& key) {
    const double x = cover.width * key.scale / 2, y = cover.height * key.scale / 2;
    return {key.x - x, 1 - key.x - x, key.y - y, 1 - key.y - y};
}
std::vector<Motion> keysOf(const Clip& clip) {
    return clip.look.motion.empty() ? std::vector{Motion{}} : clip.look.motion;
}
bool alone(const Sequence& cut, const Clip& clip) {
    return std::ranges::none_of(cut.clips, [&](const Clip& other) {
        return other.id != clip.id && shows(cut, other) &&
               shared(placed(*other.picture), placed(*clip.picture)) > 0;
    });
}
// A move is straight between two keys, so an edge shows most at one of them.
std::optional<Finding> bareEdge(const Sequence& cut, const Clip& clip, const Cover& cover) {
    constexpr double visible = .005, deliberate = .12;
    if (cover.bar() > visible)
        return {};
    const Motion* worst = nullptr;
    double most = visible;
    const auto keys = keysOf(clip);
    for (const auto& key : keys) {
        const auto edges = uncovered(cover, key);
        const auto bare = std::ranges::count_if(edges, [](double edge) { return edge > visible; });
        const double widest = std::ranges::max(edges);
        // A picture made smaller on purpose stands free on all sides or far from one.
        if (bare == 4 || widest > deliberate)
            return {};
        if (key.opacity > 0 && widest > most) {
            most = widest;
            worst = &key;
        }
    }
    if (!worst || !alone(cut, clip))
        return {};
    Finding found{Finding::Kind::Edge,
                  clip.picture->at + worst->frame,
                  1,
                  clip.id,
                  "This move uncovers the edge of the picture",
                  "A black strip shows at the side of the frame. Zoom in a little more here."};
    auto look = clip.look;
    auto& key = *std::ranges::find(look.motion, worst->frame, &Motion::frame);
    key.scale = std::max((1 + 2 * std::abs(key.x - .5)) / cover.width,
                         (1 + 2 * std::abs(key.y - .5)) / cover.height);
    offer(found, cut, "Zoom to cover", AdjustLook{clip.id, look});
    return found;
}
// Fewer or more frames than the film has, at an uneven beat. Twice or half as many is even.
bool stutters(const Clip& clip, Rate rate) {
    const double ratio = clip.source.rate.fps() / rate.fps();
    const double beat = ratio < 1 ? 1 / ratio : ratio;
    return clip.speed == 100 && std::abs(beat - std::round(beat)) * rate.fps() > .5;
}
// The same trouble in many shots is one line, and Show goes to the first of them.
struct Group {
    int count = 0;
    const Clip* first = nullptr;
    void add(const Clip& clip) {
        ++count;
        if (!first || clip.picture->at < first->picture->at)
            first = &clip;
    }
    Finding finding(Finding::Kind kind, QString text, QString advice) const {
        return {kind,      first->picture->at, first->picture->range.size(),
                first->id, std::move(text),    std::move(advice)};
    }
};
void addBars(QList<Finding>& found, const Sequence& cut, const Group& barred, int total, bool sides,
             QSize canvas) {
    if (!barred.count)
        return;
    const bool most = 2 * barred.count > total;
    found.append(barred.finding(Finding::Kind::Bars,
                                shots(barred.count) + (barred.count == 1 ? " leaves" : " leave") +
                                    " black bars " +
                                    (barred.count > 1 ? "at the edges"
                                     : sides          ? "at the sides"
                                                      : "at the top and bottom"),
                                most ? "Most of the film has another shape than its first shot. Choose "
                                       "the right one in Frame shape."
                                     : "The footage has another shape than the film. Fill the frame to "
                                       "crop it, or keep the bars."));
    const int part = std::gcd(canvas.width(), canvas.height());
    if (!most)
        offer(found.last(), cut, "Fill frame",
              SetFrame{{canvas.width() / part, canvas.height() / part, true}});
}
QString decimal(double value) {
    return QString::number(value, 'g', 4);
}
} // namespace
QList<Finding> checkDelivery(const Sequence& cut, const Library& files, QSize canvas) {
    constexpr double softest = 1.8; // 720p in a 1080p film is 1.5 and holds up.
    QList<Finding> found;
    Group barred, soft, uneven;
    int total = 0;
    bool sides = false;
    double enlarged = 0;
    for (const auto& clip : cut.clips) {
        const auto file = files.find(clip.source.id);
        if (!shows(cut, clip) || file == files.end() || file->second.width <= 0 ||
            file->second.height <= 0)
            continue;
        ++total;
        const auto cover = coverOf(file->second, canvas, cut.frame.width && cut.frame.fill);
        // Bars in a shape chosen in Frame shape were chosen too.
        if (!cut.frame.width && cover.bar() > .015 && clip.look.motion.empty() && alone(cut, clip)) {
            barred.add(clip);
            sides = cover.width < cover.height;
        }
        add(found, bareEdge(cut, clip, cover));
        const double zoom = std::ranges::max(keysOf(clip), {}, &Motion::scale).scale;
        const double size = cover.width * canvas.width() * zoom / file->second.width;
        if (size > softest)
            soft.add(clip);
        enlarged = std::max(enlarged, size);
        if (stutters(clip, cut.rate))
            uneven.add(clip);
    }
    addBars(found, cut, barred, total, sides, canvas);
    if (soft.count)
        found.append(soft.finding(
            Finding::Kind::Soft,
            shots(soft.count) + (soft.count == 1 ? " is" : " are") + " enlarged up to " +
                QString::number(enlarged, 'f', 1) + " times",
            "That looks soft on a large screen. Use a larger version, zoom in less, or export "
            "a smaller movie."));
    if (uneven.count)
        found.append(uneven.finding(
            Finding::Kind::FrameRate,
            QString("%1 at %2 fps in a %3 fps film")
                .arg(uneven.count == 1 ? shots(1) + " runs"
                                       : shots(uneven.count) + " run at another rate, the first",
                     decimal(uneven.first->source.rate.fps()), decimal(cut.rate.fps())),
            "Frames are skipped or doubled unevenly, so steady movement can stutter. Watch it once, or "
            "use footage "
            "at the rate of the film."));
    inOrder(found);
    return found;
}
std::optional<Finding> checkCaptions(const Sequence& cut, const Speech& speech) {
    if (!cut.captions.on)
        return {};
    std::set<Id> sources;
    const Clip* first = nullptr;
    for (const auto& clip : cut.clips)
        if (sounds(cut, clip) && !speech.contains(clip.audioSource().id)) {
            sources.insert(clip.audioSource().id);
            if (!first || clip.sound->at < first->sound->at)
                first = &clip;
        }
    if (!first)
        return {};
    return Finding{
        Finding::Kind::Captions,
        first->sound->at,
        first->sound->range.size(),
        first->id,
        sources.size() == 1
            ? QString("Captions are on, but one sound was never transcribed")
            : QString("Captions are on, but %1 sounds were never transcribed").arg(sources.size()),
        "Anything said there has no caption. Choose Transcribe in Transcript."};
}

QList<Finding> checkCast(const Sequence& cut, const Library& files, const Book& book) {
    struct Use {
        const Clip* clip;
        QString version;
    };
    QMap<std::pair<QString, QString>, std::vector<Use>> uses; // By reference and view.
    for (const auto& clip : cut.clips) {
        const auto file = files.find(clip.source.id);
        if (!shows(cut, clip) || file == files.end())
            continue;
        const auto digest = QString::fromStdString(file->second.digest);
        const auto take = std::ranges::find(book.takes, digest, &Take::digest);
        if (take == book.takes.end())
            continue;
        for (const auto& pin : take->references)
            uses[{pin.asset, pin.view}].push_back({&clip, pin.version});
    }
    QList<Finding> found;
    for (auto [key, shown] : uses.asKeyValueRange()) {
        const auto asset = std::ranges::find(book.assets, key.first, &Asset::id);
        if (asset == book.assets.end())
            continue;
        const auto number = [&](const QString& id) {
            const auto version = std::ranges::find(asset->versions, id, &View::id);
            return version == asset->versions.end() ? 0 : version->number;
        };
        const auto weight = [&](const Use& use) {
            return std::pair(std::ranges::count(shown, use.version, &Use::version), number(use.version));
        };
        const auto usual = std::ranges::max(shown, {}, weight).version;
        Group other;
        for (const auto& use : shown)
            if (use.version != usual)
                other.add(*use.clip);
        if (!other.count || !number(usual))
            continue;
        const auto odd = std::ranges::find(shown, other.first, &Use::clip)->version;
        found.append(other.finding(
            Finding::Kind::Cast,
            QString("“%1” may look different in %2, made from version %3 of its picture")
                .arg(asset->name, other.count == 1 ? QString("this shot") : shots(other.count))
                .arg(number(odd)),
            QString("The other shots use version %1. If you see a difference, make this shot again.")
                .arg(number(usual))));
    }
    inOrder(found);
    return found;
}

namespace {
using media::StripFrame;
double difference(const StripFrame& a, const StripFrame& b) {
    const auto size = std::min(a.size(), b.size());
    double sum = 0;
    for (qsizetype i = 0; i < size; ++i)
        sum += std::abs(int(uchar(a[i])) - int(uchar(b[i])));
    return size ? sum / double(size) : 0;
}
// The mean of red, green and blue.
std::array<double, 3> means(const StripFrame& frame) {
    std::array<double, 3> sum{};
    for (qsizetype i = 0; i < frame.size(); ++i)
        sum[size_t(i % 3)] += uchar(frame[i]);
    for (auto& value : sum)
        value /= std::max(1., double(frame.size()) / 3);
    return sum;
}
double brightness(const StripFrame& frame) {
    const auto [red, green, blue] = means(frame);
    return (red + green + blue) / 3;
}
double texture(const StripFrame& frame) {
    const double mean = brightness(frame);
    double sum = 0;
    for (const char value : frame)
        sum += std::abs(uchar(value) - mean);
    return frame.isEmpty() ? 0 : sum / double(frame.size());
}
// The usual change between neighboring frames.
double pace(const media::Strip& frames) {
    std::vector<double> steps;
    for (qsizetype i = 1; i < frames.size(); ++i)
        steps.push_back(difference(frames[i - 1], frames[i]));
    if (steps.empty())
        return 0;
    const auto middle = steps.begin() + std::ssize(steps) / 2;
    std::ranges::nth_element(steps, middle);
    return *middle;
}
constexpr double moving = .35; // Mean levels between frames. Less is grain.
// Black that stops from one frame to the next. Footage that fades up from black is left alone.
int blackFrames(const auto& frames) {
    const auto lit =
        std::ranges::find_if(frames, [](const StripFrame& frame) { return brightness(frame) >= 5; });
    return lit != frames.end() && brightness(*lit) > 20 ? int(lit - frames.begin()) : 0;
}
int positionOf(const Clip& clip, Rate rate, int sourceFrame) {
    return clip.picture->range.first + timelineFrame(clip, rate, sourceFrame) - clip.picture->at;
}
} // namespace
std::optional<Finding> checkOpening(const Sequence& cut, const Clip& clip, const media::Strip& head) {
    const int black = blackFrames(head);
    if (!black || clip.look.fadeIn)
        return {};
    const int first = positionOf(clip, cut.rate, footageOf(clip, cut.rate).shown.first + black);
    const int frames = first - clip.picture->range.first;
    Finding found{Finding::Kind::Dark,
                  clip.picture->at,
                  frames,
                  clip.id,
                  "The footage starts with " + length(frames, cut.rate) + " of black",
                  "The black is in the file itself. Trim it away."};
    offer(found, cut, "Trim black", Trim{clip.id, {first, clip.picture->range.end}, true});
    return found;
}
std::optional<Finding> checkEnding(const Sequence& cut, const Clip& clip, const media::Strip& tail) {
    const auto shown = footageOf(clip, cut.rate).shown;
    const auto ending = [&](Finding::Kind kind, int lost, const QString& text, const QString& advice,
                            const QString& label) {
        const auto& range = clip.picture->range;
        const int end = positionOf(clip, cut.rate, shown.end - lost), frames = range.end - end;
        Finding found{kind,    clip.picture->end() - frames,       frames,
                      clip.id, text.arg(length(frames, cut.rate)), advice};
        offer(found, cut, label, Trim{clip.id, {range.first, end}, true});
        return found;
    };
    const media::Strip backward(tail.rbegin(), tail.rend());
    if (const int black = blackFrames(backward); black && !clip.look.fadeOut)
        return ending(Finding::Kind::Dark, black, "The footage ends with %1 of black",
                      "The black is in the file itself. Trim it away.", "Trim black");
    int held = 0;
    while (held + 1 < tail.size() && difference(backward[held], backward[held + 1]) < .05)
        ++held;
    const double seconds = held * 100. / clip.speed / clip.source.rate.fps();
    // Without movement before it, this is a still picture. With keys, the camera moves over it.
    if (seconds < .75 || clip.look.motion.size() > 1 || pace(tail.first(tail.size() - held)) < moving)
        return {};
    return ending(
        Finding::Kind::Freeze, held, "The shot freezes for its last %1",
        "Models often stop moving before the shot is over. Trim it, or leave it if you want a hold.",
        "Trim freeze");
}
const Clip* continuedFrom(const Sequence& cut, const Clip& clip) {
    const auto* prior = shows(cut, clip) && !clip.dissolve ? cut.before(clip) : nullptr;
    return prior && prior->source.id != clip.source.id ? prior : nullptr;
}
namespace {
bool gradedAlike(Look a, Look b) {
    for (auto* look : {&a, &b}) {
        look->fadeIn = look->fadeOut = 0;
        look->motion.clear();
        look->graphic = {};
    }
    return a == b;
}
std::optional<Finding> colorJump(const Clip& clip, const StripFrame& last, const StripFrame& next) {
    const auto before = means(last), after = means(next);
    std::array<double, 3> change{};
    for (size_t i = 0; i < 3; ++i)
        change[i] = after[i] - before[i];
    const auto [least, most] = std::ranges::minmax(change);
    if (std::max(std::abs(least), std::abs(most)) < 5)
        return {};
    const bool lighter = least > 2, darker = most < -2;
    const auto percent =
        QString::number(std::lround(std::abs(change[0] + change[1] + change[2]) / 3 / 2.55));
    return Finding{Finding::Kind::Color,
                   clip.picture->at,
                   1,
                   clip.id,
                   lighter || darker ? "The shot gets " + percent + "% " +
                                           (lighter ? "lighter" : "darker") + " at this cut"
                                     : QString("The color shifts at this cut"),
                   "Both shots show the same scene, so the join is visible. Balance them with Match "
                   "shots & sound."};
}
} // namespace
QList<Finding> checkJoin(const Sequence& cut, const Clip& clip, const media::Strip& before,
                         const media::Strip& head) {
    constexpr double sameScene = 4, plain = 6;
    const auto* prior = continuedFrom(cut, clip);
    if (!prior || before.size() < 4 || head.size() < 4 || texture(before.last()) < plain)
        return {};
    const auto seam = media::motionSeam(before, head);
    auto opening = head.first();
    for (qsizetype i = 0; i < opening.size(); ++i) {
        const auto& match = seam.color[size_t(i % 3)];
        opening[i] =
            char(std::clamp(int(std::lround(uchar(opening[i]) * match.gain + match.offset)), 0, 255));
    }
    const auto nearest =
        std::ranges::min(before, {}, [&](const auto& frame) { return difference(frame, opening); });
    if (difference(nearest, opening) > sameScene)
        return {}; // Another scene. There is nothing to carry on.
    QList<Finding> found;
    const double step = pace(before);
    if (step >= moving && seam.skip &&
        (seam.skip > 1 || difference(before.last(), opening) < step / 2)) {
        const int first = positionOf(clip, cut.rate, footageOf(clip, cut.rate).shown.first + seam.skip);
        const int frames = first - clip.picture->range.first;
        found.append({Finding::Kind::Replay, clip.picture->at, frames, clip.id,
                      "This shot opens with " + frameCount(frames) + " you have already seen",
                      "It continues the shot before, but goes back a moment first. Trim its start for a "
                      "smooth join."});
        offer(found.last(), cut, "Trim repeat", Trim{clip.id, {first, clip.picture->range.end}, true});
    }
    if (gradedAlike(prior->look, clip.look))
        add(found, colorJump(clip, before.last(), head.first()));
    return found;
}
} // namespace aureon::creative

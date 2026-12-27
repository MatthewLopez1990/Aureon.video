#include "Studio.hpp"
#include "creative/GraphicLayers.hpp"
#include "creative/Handoff.hpp"
#include "media/Codec.hpp"
#include "media/Graphics.hpp"
#include "media/Sound.hpp"
#include <QDirIterator>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace aureon::desktop {
using media::ensure;
void Studio::writeHandoff(const QUrl& destination, const QString& format) {
    if (!occupied() || busy())
        return;
    const auto path = destination.toLocalFile();
    const QFileInfo file(path);
    const auto suffix = format == "review"     ? "html"
                        : format == "edl"      ? "edl"
                        : format == "chapters" ? "txt"
                        : format == "otio"     ? "otio"
                                               : "csv";
    if (path.isEmpty() || !file.isAbsolute() || file.suffix().toLower() != suffix)
        return fail(QString("Choose a local .%1 file for this handoff.").arg(suffix));
    if (file.exists() || file.isSymLink())
        return fail("Choose a new name. The existing file was left unchanged.");
    run(
        "Preparing handoff", true,
        [this, format, file, cut = state->view.sequence.id,
         version = revision()](Workspace& worker, const media::Work& work) {
            const auto view = worker.current().read();
            validateBase(view.sequence, cut, version);
            const auto bytes = creative::handoff(view, format);
            QTemporaryDir temp(file.absolutePath() + "/.aureon-handoff-XXXXXX");
            ensure(temp.isValid(), "Choose a writable destination folder.");
            QFile staged(temp.filePath("handoff"));
            ensure(!bytes.isEmpty() && staged.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
                       staged.write(bytes) == bytes.size() && staged.flush(),
                   "Could not save the handoff.");
            staged.close();
            work.check();
            media::publish(staged.fileName(), file.absoluteFilePath());
            return [this, file] { emit notice("Saved " + file.fileName()); };
        },
        false);
}
void Studio::dragVolume(int original, int frame, double gain) {
    if (!canTrim() || busy() || !clip().sound)
        return;
    dragVolumeFor(selectedId(), original, frame, gain);
}
void Studio::levelClipAudio(const QString& clipId) {
    if (!state || readOnly() || busy())
        return;
    const auto& seq = state->view.sequence;
    const auto* c = seq.find(clipId.toStdString());
    if (!c || !c->sound)
        return fail("Select a clip with audio to level.");
    if (seq.audio[c->sound->lane].locked)
        return fail("Unlock the audio track to level this clip.");
    const auto srcIt = state->sources.find(c->audioSource().id);
    if (srcIt == state->sources.end() || !srcIt->second)
        return fail("Audio preview unavailable for this clip.");
    const auto& pcm = srcIt->second->pcm;
    const int audioSpeed = c->effectiveAudioSpeed();
    const Sample first = seq.rate.sampleAt(c->sound->range.first) * audioSpeed / 100;
    const Sample end = seq.rate.sampleAt(c->sound->range.end) * audioSpeed / 100;
    double clipGain = c->mix.gain;
    const auto keys = media::planClipLeveling(pcm, first, end, seq.rate, audioSpeed, clipGain, -16.0);
    auto mix = c->mix;
    mix.gain = std::clamp(std::round(clipGain * 100.0) / 100.0, 0.1, 4.0);
    mix.volume = keys;
    if (mix != c->mix)
        dispatch(Edits{AdjustSound{c->id, mix}}, c->id, false,
                 [this] { emit notice("Clip audio leveled for consistent volume"); });
    else
        emit notice("Clip audio is already balanced");
}
void Studio::dip(int start, int end, int edge, double level) {
    if (!canTrim() || !clip().sound || busy())
        return;
    if (start < 0 || end > clip().sound->range.size() || edge < 1 || end - start <= 2LL * edge ||
        level < 0 || level > 1)
        return fail("Keep two fades and a hold inside the selected audio.");
    auto m = clip().mix;
    const auto levelAt = [&](int f) {
        auto it = std::ranges::lower_bound(m.volume, f, {}, &VolumeKey::frame);
        if (m.volume.empty())
            return 1.;
        if (it == m.volume.end())
            return m.volume.back().gain;
        if (it == m.volume.begin())
            return it->gain;
        auto before = std::prev(it);
        return std::lerp(before->gain, it->gain,
                         double(f - before->frame) / (it->frame - before->frame));
    };
    const double a = levelAt(start), b = levelAt(end);
    std::erase_if(m.volume, [&](auto k) { return k.frame >= start && k.frame <= end; });
    m.volume.insert(m.volume.end(), {{start, a}, {start + edge, level}, {end - edge, level}, {end, b}});
    std::ranges::sort(m.volume, {}, &VolumeKey::frame);
    if (m != clip().mix)
        dispatch(Edits{AdjustSound{active, m}});
}
void Studio::limitMix() {
    if (ready() && !busy() && !readOnly() && !limiting())
        dispatch(Edits{SetLimiter{true}});
}
void Studio::audioOptions(bool bypass, bool noise, bool limiter) {
    if (!ready() || busy())
        return;
    Edits edits;
    if (chosen && clip().sound) {
        auto mix = clip().mix;
        mix.bypass = bypass;
        mix.reduceNoise = noise;
        if (mix != clip().mix)
            edits.emplace_back(AdjustSound{active, mix});
    }
    if (limiting() != limiter)
        edits.emplace_back(SetLimiter{limiter});
    if (!edits.empty())
        dispatch(edits);
}
double Studio::loudness() const {
    if (!ready() || !hasAudio())
        return -96;
    const auto start = state->preview->virtualFrames ? 0 : rate().sampleAt(first());
    return media::momentary(state->preview->pcm, start,
                            start + rate().sampleAt(transport.position() + 1));
}
void Studio::catalogue(const QString& id, const QString& bin, const QString& tags) {
    organizeMedia({QVariantMap{{"id", id}, {"bin", bin}, {"tags", tags}}});
}
void Studio::organizeMedia(const QVariantList& changes) {
    if (!state || readOnly() || busy() || changes.isEmpty())
        return;
    auto data = state->metadata;
    for (const auto& item : changes) {
        const auto values = item.toMap();
        const auto id = values["id"].toString();
        const auto bin = values["bin"].toString().trimmed(), tags = values["tags"].toString().trimmed();
        if (!state->view.library.contains(id.toStdString()))
            return fail("The file list changed. Select the group again.");
        if (bin.size() > 80 || tags.size() > 500)
            return fail("Shorten the bin or tags.");
        data[id] = QVariantMap{{"bin", bin}, {"tags", tags}};
    }
    if (data == state->metadata)
        return;
    run("Organizing media", false, [this, data](Workspace& w, const media::Work& work) {
        auto doc = w.current().document("bins");
        doc.body = QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact).toStdString();
        w.current().put({doc});
        return [this, next = w.refresh(work)] { publish(next); };
    });
}
void Studio::relinkCard(const QUrl& folder) {
    if (!state || readOnly() || busy() || localPath(folder).isEmpty())
        return;
    run("Finding matching originals", true,
        [this, root = localPath(folder), engine = mediaEngine()](Workspace& w, const media::Work& work) {
            auto view = w.current().read();
            std::map<std::string, std::vector<Id>> missing;
            for (const auto& [id, file] : view.library) {
                if (file.origin != Origin::Link)
                    continue;
                try {
                    media::verifySource(file, engine.sourcePath(w.current().folder(), file), work);
                } catch (const media::SourceUnavailable&) {
                    missing[file.digest].push_back(id);
                }
            }
            ensure(!missing.empty(), "All linked originals already match.");
            std::map<Id, QString> found;
            QDirIterator it(root, QDir::Files | QDir::Readable | QDir::NoSymLinks,
                            QDirIterator::Subdirectories);
            while (!missing.empty() && it.hasNext()) {
                work.check();
                const auto path = it.next();
                std::string hash;
                try {
                    hash = media::hashFile(path, work);
                } catch (const std::exception&) {
                    work.check();
                    continue;
                }
                const auto row = missing.find(hash);
                if (row == missing.end())
                    continue;
                for (const auto& id : row->second) {
                    auto file = view.library.at(id);
                    file.locator = path.toStdString();
                    try {
                        engine.open(w.current().folder(), file, work);
                        found[id] = path;
                    } catch (const std::exception&) {
                        work.check();
                    }
                }
                if (found.contains(row->second.front()))
                    missing.erase(row);
            }
            ensure(!found.empty(), "No matching originals were found in that folder.");
            work.check();
            w.current().relocate(found);
            for (const auto& [id, path] : found)
                w.invalidate(id, {});
            return [this, next = w.refresh({}), count = found.size()] {
                publish(next);
                emit notice(QString("Verified and relinked %1 originals").arg(count));
            };
        });
}
void Studio::fillRange(const QString& id, int first, int end, bool overlay) {
    if (!state || !ready() || first < 0 || end <= first || end > duration())
        return fail("Choose a range inside the timeline.");
    const auto it = state->view.library.find(id.toStdString());
    if (it == state->view.library.end() || it->second.source.audioOnly)
        return fail("Keep a video in the bin first.");
    const auto& source = it->second.source;
    if (source.available(rate()) < end - first)
        return fail("This take is too short. Shorten the selected range.");
    const auto c = clipFrom(newId(), source, {0, end - first}, first, overlay ? 1 : 0, -1);
    dispatch(Edits{Place{c}}, c.id, true);
}

namespace {
struct Alignment {
    int offset, drift;
};
// Compare short RMS envelopes at the head and tail of the overlap. Positive
// lag means the camera recorded more pre-roll than the master recorder.
int correlate(const std::vector<float>& master, const std::vector<float>& camera, int from, int to,
              int low, int high, const media::Work& work) {
    const int minCount = std::max(100, (to - from) / 3);
    double best = -1;
    int lag = 0;
    for (int shift = low; shift <= high; ++shift) {
        if (shift % 64 == 0)
            work.check();
        const int start = std::max(from, -shift), end = std::min(to, int(camera.size()) - shift);
        int n = end - start;
        if (n < minCount)
            continue;
        double sx = 0, sy = 0, xy = 0, xx = 0, yy = 0;
        for (int i = start; i < end; ++i) {
            double x = master[i], y = camera[i + shift];
            sx += x;
            sy += y;
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        const double variance = (xx - sx * sx / n) * (yy - sy * sy / n);
        if (variance < 1e-12)
            continue;
        const auto score = (xy - sx * sy / n) / std::sqrt(variance);
        if (score > best + 1e-6 || (std::abs(score - best) < 1e-6 && std::abs(shift) < std::abs(lag))) {
            best = score;
            lag = shift;
        }
    }
    ensure(best > .42, "No reliable waveform match. Choose recordings with shared, distinct audio.");
    return lag;
}
Alignment alignAudio(const std::vector<float>& master, const std::vector<float>& camera, Rate rate,
                     const media::Work& work) {
    const int head = correlate(master, camera, 0, std::min(6000, int(master.size())), -3000, 3000, work);
    const int end = std::min(int(master.size()), int(camera.size()) - head);
    const int tail =
        correlate(master, camera, std::max(0, end - 1200), end, head - 150, head + 150, work);
    return {qRound(head * rate.fps() / levelsPerSecond),
            qRound((tail - head) * rate.fps() / levelsPerSecond)};
}
} // namespace
void Studio::interview(const QString& cameraA, const QString& cameraB, const QString& recorder) {
    if (!ready() || readOnly() || busy())
        return;
    if (cameraA == cameraB)
        return fail("Choose two different camera clips.");
    run("Synchronizing camera waveforms", true,
        [this, a = cameraA.toStdString(), b = cameraB.toStdString(), r = recorder.toStdString(),
         engine = mediaEngine()](Workspace& w, const media::Work& work) {
            auto view = w.current().read();
            const auto& library = view.library;
            const auto rate = view.sequence.rate;
            auto levels = [&](const Id& id) {
                const auto& file = library.at(id);
                ensure(file.source.hasAudio, "All three sources need recorded sound.");
                auto preview = engine.open(w.current().folder(), file, work);
                return media::soundLevels(preview->pcm);
            };
            const auto& first = library.at(a).source;
            const auto& second = library.at(b).source;
            const auto& sound = library.at(r).source;
            ensure(!first.audioOnly && !second.audioOnly, "Select two picture sources.");
            const auto master = levels(r);
            const auto one = alignAudio(master, levels(a), rate, work),
                       two = alignAudio(master, levels(b), rate, work);
            const int start = std::max({0, -one.offset, -two.offset});
            const int end = std::min({sound.available(rate), first.available(rate) - one.offset,
                                      second.available(rate) - two.offset});
            ensure(end > start, "No common duration.");
            auto A = clipFrom(newId(), first, {start + one.offset, end + one.offset}, 0, 0, -1);
            auto B = clipFrom(newId(), second, {start + two.offset, end + two.offset}, 0, 1, -1);
            auto R = clipFrom(newId(), sound, {start, end}, 0, -1, 0);
            A.label = "Camera A";
            B.label = "Camera B · sync";
            R.label = "Master recorder";
            Track hidden;
            hidden.muted = true;
            Edits group{Place{A}, Place{B}, Place{R}, TrackMix{1, hidden, Lane::Video}};
            if (one.drift || two.drift)
                group.emplace_back(Marker{std::max(0, end - start - 1), true});
            work.check();
            auto next = w.edit(view.command(Draft{newId(), "Interview", group, true}), {});
            const auto summary = QString("Aligned A %1f / B %2f · tail drift %3f / %4f")
                                     .arg(one.offset)
                                     .arg(two.offset)
                                     .arg(one.drift)
                                     .arg(two.drift);
            return [this, next, summary] {
                publish(next);
                emit notice(summary);
            };
        });
}
void Studio::switchAngle(int start, int end) {
    if (!ready() || busy() || readOnly())
        return;
    const auto& seq = state->view.sequence;
    const auto camera = std::ranges::find_if(seq.clips, [&](const Clip& c) {
        return c.picture && c.label == "Camera B · sync" && c.picture->covers(start) &&
               c.picture->end() >= end;
    });
    if (camera == seq.clips.end() || start < 0 || end <= start)
        return fail("Choose a range within a synchronized interview.");
    // Only earlier B switches can be replaced. Rise above every other clip in that range,
    // including a muted cutaway that the user might want to show again later.
    int lane = camera->picture->lane + 1;
    for (const auto& c : seq.clips) {
        if (!c.picture || c.picture->end() <= start || c.picture->at >= end)
            continue;
        if (c.label != "Angle B" || c.source.id != camera->source.id || c.sound)
            lane = std::max(lane, c.picture->lane + 1);
    }
    while (lane < videoTracks && (seq.video[lane].locked || !seq.visible(lane)))
        ++lane;
    if (lane >= videoTracks)
        return fail("Make a visible, unlocked track above the cutaways for Camera B.");
    const int offset = camera->picture->sourceFrame(start);
    auto cut = clipFrom(newId(), camera->source, {offset, offset + end - start}, start, lane, -1);
    cut.speed = camera->speed;
    cut.look = camera->look;
    // A switch uses only this part of the synchronized picture, with any motion rebased to its start.
    if (!cut.look.motion.empty() || cut.look.fadeIn || cut.look.fadeOut) {
        const auto trimmed = excerpt(*camera, start, end);
        cut.look = trimmed.look;
    }
    cut.label = "Angle B";
    dispatch(Edits{Place{cut, Placement::Overwrite}}, cut.id, true);
}
#ifdef Q_OS_MACOS
QList<QRectF> faceBounds(const QImage&);
#endif
QVariantList Studio::cropWarnings() const {
    return sequenceId() == reportCut ? cropReport : QVariantList{};
}
void Studio::verticalCut() {
    if (!ready() || busy() || readOnly())
        return;
    run("Checking vertical framing", true,
        [this, sources = state->sources](Workspace& w, const media::Work& work) {
            auto view = w.current().read();
            const auto& seq = view.sequence;
            QVariantList report;
            auto flag = [&](int frame, QString reason) {
                report.append(QVariantMap{{"frame", frame}, {"reason", reason}});
            };
            for (const auto& l : seq.layers)
                if (const auto box = creative::graphicBox(l, seq.rate.fps(), 9 / 16.);
                    box.left() < .05 || box.right() > .95 || box.top() < .05 || box.bottom() > .95)
                    flag(l.span.first, "Graphic near the title-safe edge");
            for (const auto& clip : seq.clips) {
                if (!clip.picture || !seq.visible(clip.picture->lane))
                    continue;
                const auto& p = *clip.picture;
                if (!clip.look.graphic.title.empty())
                    flag(p.at, "Verify title wrapping");
                for (int i : {0, p.range.size() / 2, p.range.size() - 1}) {
                    work.check();
                    const auto image =
                        sources.at(clip.source.id)->frame(clip.frameAt(p.range.first + i, seq.rate));
                    const auto motion = motionAt(clip.look, i);
                    const double aspect = double(image.width()) / image.height() * 16 / 9;
                    const double width = std::max(1., aspect) * motion.scale,
                                 height = std::max(1., 1 / aspect) * motion.scale;
                    const QRectF keep(.5 - motion.x / width, .5 - motion.y / height, 1 / width,
                                      1 / height);
#ifdef Q_OS_MACOS
                    if (std::ranges::any_of(faceBounds(image),
                                            [&](const QRectF& r) { return !keep.contains(r); })) {
                        flag(p.at + i, "Possible cropped face");
                        break;
                    }
#else
                if(!keep.contains(QRectF(0,0,1,1))){flag(p.at+i,"Inspect cropped edges for faces");break;}
#endif
                }
            }
            Edits edits;
            if (seq.frame != Frame{9, 16, true})
                edits.emplace_back(SetFrame{{9, 16, true}});
            const auto id = newId();
            work.check();
            auto next = w.edit(view.command(Draft{id, "Vertical · 9×16", edits}), {});
            return [this, next, report, id] {
                cropReport = report;
                reportCut = QString::fromStdString(id);
                publish(next);
                emit notice(QString("Vertical copy · %1 framing checks").arg(report.size()));
            };
        });
}
} // namespace aureon::desktop

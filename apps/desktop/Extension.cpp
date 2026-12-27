#include "media/Extension.hpp"
#include "Film.hpp"
#include "Studio.hpp"
#include "creative/EditRequest.hpp"
#include "creative/LocalMedia.hpp"
#include "creative/ShotFix.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
QImage fitEdgeFrame(QImage img) {
    if (img.isNull())
        return img;
    const int minEdge = std::min(img.width(), img.height());
    if (minEdge < 320) {
        const double up = 320.0 / std::max(1, minEdge);
        img = img.scaled(int(std::ceil(img.width() * up)), int(std::ceil(img.height() * up)),
                         Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (std::max(img.width(), img.height()) > 2048)
        img = img.scaled(2048, 2048, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}
QString uniqueAssetName(const creative::Book& book, const QString& base) {
    auto used = [&](const QString& candidate) {
        return std::ranges::any_of(book.assets, [&](const creative::Asset& a) {
            return a.name.compare(candidate, Qt::CaseInsensitive) == 0;
        });
    };
    if (!used(base))
        return base;
    for (int n = 2; n < 1000; ++n) {
        const QString next = QString("%1 %2").arg(base).arg(n);
        if (!used(next))
            return next;
    }
    return base + " " + creative::fresh().left(6);
}
namespace {
using media::ensure;
using media::PreviewMap;
using media::Work;

void pushRippleMoves(const Sequence& seq, const Clip& base, int cutAt, int delta, Edits& edits) {
    if (delta <= 0)
        return;
    std::vector<const Clip*> following;
    for (const auto& other : seq.clips)
        if (other.id != base.id && other.lead().at >= cutAt)
            following.push_back(&other);
    std::ranges::sort(following, [](const Clip* a, const Clip* b) {
        return a->lead().at > b->lead().at;
    });
    for (const auto* other : following) {
        const int vLane = other->picture ? other->picture->lane : 0;
        const int aLane = other->sound ? other->sound->lane : 0;
        edits.emplace_back(Move{other->id, other->lead().at + delta, vLane, aLane});
    }
}

void writeExtendedAudio(const QByteArray& origPcm, const QByteArray* takePcm, int keepStart,
                        int keepEnd, Rate srcRate, Sample extraSamples, bool atStart,
                        const QString& wavPath, const Work& work) {
    const Sample s0 = srcRate.sampleAt(keepStart);
    const Sample s1 = srcRate.sampleAt(keepEnd);
    const QByteArray slice = origPcm.mid(s0 * 4, std::max<Sample>(0, s1 - s0) * 4);
    const QByteArray joined = takePcm ? media::stitchAudioExtension(slice, *takePcm, extraSamples, atStart)
                                      : media::extendAudio(slice, extraSamples, atStart, work);
    creative::writeStereo(wavPath, joined);
}

int snapDuration(const providers::Route& r, int seconds) {
    const int clamped = std::clamp(seconds, std::max(1, r.minSeconds), std::max(1, r.maxSeconds));
    const int step = std::max(1, r.durationStep());
    const int offset = clamped - std::max(1, r.minSeconds);
    const int snapped = std::max(1, r.minSeconds) + ((offset + step / 2) / step) * step;
    return std::clamp(snapped, std::max(1, r.minSeconds), std::max(1, r.maxSeconds));
}

State commitClipExtension(Workspace& w, const media::Engine& engine, const Sequence& seq,
                          const Library& library, const PreviewMap& sources, const Id& clipId,
                          const QString& takePath, int target, bool atStart, int extraFrames,
                          int videoMode, bool ripple, const Work& work) {
    const auto* orig = seq.find(clipId);
    ensure(orig, "The selected clip is no longer on the timeline.");
    ensure(extraFrames >= 1 && extraFrames <= 120 * 60, "Choose a valid extension length.");
    const bool hasPic = bool(orig->picture);
    const bool hasSnd = bool(orig->sound);
    const bool doVideo = (target == 0 || target == 2) && hasPic;
    const bool doAudio = (target == 1 || target == 2) && hasSnd;
    ensure(doVideo || doAudio, "Select a clip with video or audio to extend.");

    const QString folder = w.current().folder();
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage the extended clip.");
    Clip updated = *orig;
    std::vector<MediaFile> incoming;
    const Work quiet{work.cancelled, {}};

    const bool hasTake = !takePath.isEmpty();
    const bool takeHasAudio =
        hasTake && engine.inspect(takePath, work).hasAudio;
    const bool takeAudioOnly =
        hasTake && engine.inspect(takePath, work).audioOnly;

    if (doVideo) {
        const auto& vFile = library.at(orig->source.id);
        const QString vPath = engine.sourcePath(folder, vFile);
        const int srcFirst = orig->frameAt(orig->picture->range.first, seq.rate);
        const int srcEnd =
            std::min(vFile.source.frames, orig->frameAt(orig->picture->range.end - 1, seq.rate) + 1);
        const int srcExtra = std::max(
            1, int(std::lround(extraFrames * vFile.source.rate.fps() / seq.rate.fps() * orig->speed /
                               100.0)));
        const bool embedAudio = doAudio && !orig->soundSource && vFile.source.hasAudio &&
                                (!hasTake || !takeAudioOnly);
        const QString movPath = stage.filePath("extended.mov");
        if (hasTake && !takeAudioOnly) {
            const int added =
                media::stitchVideoExtension(vPath, vFile, srcFirst, srcEnd, takePath, srcExtra,
                                            atStart, embedAudio, movPath, work);
            // The shot grows by the new footage there is. Later clips follow it exactly.
            if (added < srcExtra)
                extraFrames = std::clamp(int(added * seq.rate.fps() / vFile.source.rate.fps() * 100 /
                                                 orig->speed + 1e-6),
                                         1, extraFrames);
        } else
            media::extendVideoLocally(vPath, vFile, srcFirst, srcEnd, srcExtra, atStart,
                                      videoMode == 0 ? media::LocalVideoExtend::Flow
                                                     : media::LocalVideoExtend::Hold,
                                      embedAudio, movPath, work);
        auto vAsset = engine.ingest(folder, movPath, Origin::Copy, {}, quiet);
        incoming.push_back(vAsset.file);
        updated.source = vAsset.file.source;
        const int oldLen = orig->picture->range.size();
        updated.picture->range = atStart
                                     ? Span{0, std::min(updated.available(seq.rate), oldLen + extraFrames)}
                                     : Span{orig->picture->range.first,
                                            std::min(updated.available(seq.rate),
                                                     orig->picture->range.end + extraFrames)};
        if (hasSnd) {
            const bool synced = doAudio && embedAudio &&
                                orig->sound->range == orig->picture->range &&
                                orig->effectiveAudioSpeed() == orig->speed &&
                                vAsset.file.source.hasAudio;
            if (synced) {
                updated.sound->range = updated.picture->range;
            } else if (!doAudio) {
                updated.soundSource = orig->audioSource();
                updated.soundSpeed = orig->effectiveAudioSpeed() == updated.speed
                                         ? 0
                                         : orig->effectiveAudioSpeed();
            } else {
                const auto& aFile = library.at(orig->audioSource().id);
                const auto& aPcm = sources.at(orig->audioSource().id)->pcm;
                const int aSpeed = orig->effectiveAudioSpeed();
                const int aFirst = int(std::clamp<Sample>(
                    Sample(orig->sound->range.first) * aSpeed / 100, 0, aFile.source.frames - 1));
                const int aEnd = int(std::clamp<Sample>(
                    Sample(orig->sound->range.end) * aSpeed / 100, aFirst + 1, aFile.source.frames));
                const int keepStart = atStart ? aFirst : 0;
                const int keepEnd = atStart ? aFile.source.frames : aEnd;
                const Sample extraSamples = seq.rate.sampleAt(extraFrames) * aSpeed / 100;
                QByteArray takePcm;
                if (hasTake && takeHasAudio)
                    takePcm = engine.ingest(folder, takePath, Origin::Link, {}, quiet).preview->pcm;
                const QString wavPath = stage.filePath("extended_audio.wav");
                writeExtendedAudio(aPcm, takePcm.isEmpty() ? nullptr : &takePcm, keepStart, keepEnd,
                                   aFile.source.rate, extraSamples, atStart, wavPath, work);
                auto aAsset = engine.ingest(folder, wavPath, Origin::Copy, {}, quiet);
                incoming.push_back(aAsset.file);
                updated.soundSource = aAsset.file.source;
                updated.soundSpeed = aSpeed == updated.speed ? 0 : aSpeed;
                const int sLen = orig->sound->range.size();
                updated.sound->range =
                    atStart ? Span{0, std::min(updated.audioAvailable(seq.rate), sLen + extraFrames)}
                            : Span{orig->sound->range.first,
                                   std::min(updated.audioAvailable(seq.rate),
                                            orig->sound->range.end + extraFrames)};
            }
        }
    } else {
        const auto& aFile = library.at(orig->audioSource().id);
        const auto& aPcm = sources.at(orig->audioSource().id)->pcm;
        const int aSpeed = orig->effectiveAudioSpeed();
        const int aFirst = int(std::clamp<Sample>(
            Sample(orig->sound->range.first) * aSpeed / 100, 0, aFile.source.frames - 1));
        const int aEnd = int(std::clamp<Sample>(
            Sample(orig->sound->range.end) * aSpeed / 100, aFirst + 1, aFile.source.frames));
        const int keepStart = atStart ? aFirst : 0;
        const int keepEnd = atStart ? aFile.source.frames : aEnd;
        const Sample extraSamples = seq.rate.sampleAt(extraFrames) * aSpeed / 100;
        QByteArray takePcm;
        if (hasTake && takeHasAudio)
            takePcm = engine.ingest(folder, takePath, Origin::Link, {}, quiet).preview->pcm;
        const QString wavPath = stage.filePath("extended_sound.wav");
        writeExtendedAudio(aPcm, takePcm.isEmpty() ? nullptr : &takePcm, keepStart, keepEnd,
                           aFile.source.rate, extraSamples, atStart, wavPath, work);
        auto aAsset = engine.ingest(folder, wavPath, Origin::Copy, {}, quiet);
        incoming.push_back(aAsset.file);
        if (!updated.picture) {
            updated.source = aAsset.file.source;
        } else {
            updated.soundSource = aAsset.file.source;
            updated.soundSpeed = aSpeed == updated.speed ? 0 : aSpeed;
        }
        const int sLen = orig->sound->range.size();
        updated.sound->range =
            atStart ? Span{0, std::min(updated.audioAvailable(seq.rate), sLen + extraFrames)}
                    : Span{orig->sound->range.first,
                           std::min(updated.audioAvailable(seq.rate),
                                    orig->sound->range.end + extraFrames)};
    }

    // The new file is named by this app. The shot keeps the name the editor knows.
    updated.label = clipName(*orig, library).toStdString();
    Edits edits;
    const int oldAt = orig->lead().at;
    const int oldEnd = orig->lead().end();
    if (atStart) {
        if (!ripple && oldAt >= extraFrames) {
            if (doVideo && updated.picture)
                updated.picture->at -= extraFrames;
            if (doAudio && updated.sound)
                updated.sound->at -= extraFrames;
            if (doVideo && !doAudio && updated.sound)
                updated.sound->at = orig->sound->at;
        } else {
            pushRippleMoves(seq, *orig, oldEnd, extraFrames, edits);
        }
    } else if (ripple) {
        pushRippleMoves(seq, *orig, oldEnd, extraFrames, edits);
    }
    edits.emplace_back(Replace{updated});

    auto view = w.current().read();
    auto cmd = view.command(std::move(edits));
    cmd.incoming = std::move(incoming);
    work.check();
    auto next = w.edit(cmd, {});
    next.focus = clipId;
    return next;
}
} // namespace

State Studio::extendClipInWorkspace(Workspace& w, const media::Engine& engine, const Sequence& seq,
                                     const Library& library, const media::PreviewMap& sources,
                                     const Id& clipId, int target, bool atStart, int extraFrames,
                                     int videoMode, bool ripple, const media::Work& work) {
    return commitClipExtension(w, engine, seq, library, sources, clipId, {}, target, atStart, extraFrames,
                               videoMode, ripple, work);
}

Studio::Extended Studio::extendInTurn(Workspace& w, const media::Engine& engine, State saved,
                                      const media::PreviewMap& sources,
                                      const std::vector<creative::ExtensionPlan>& plans,
                                      const media::Work& work) {
    Extended result{std::move(saved)};
    try {
        for (const auto& plan : plans) {
            work.check();
            const auto seq = result.state.view.sequence;
            if (seq.find(plan.clip))
                result.state = extendClipInWorkspace(w, engine, seq, result.state.view.library, sources,
                                                     plan.clip, plan.target, plan.atStart,
                                                     plan.extraFrames, plan.videoMode, true, work);
        }
    } catch (const std::exception& e) {
        result.stopped = work.cancelled->load() ? QString("Cancelled") : QString::fromUtf8(e.what());
    }
    return result;
}
void Studio::publish(Extended result) {
    publish(std::move(result.state));
    if (!result.stopped.isEmpty())
        emit notice(result.stopped +
                    " · Clips were not extended. The other changes are in the cut. Undo removes them.");
}

void Studio::extendClipLocally(const QString& clipId, int target, bool atStart, int extraFrames,
                               int videoMode, bool ripple) {
    if (!ready() || readOnly() || busy())
        return;
    const auto id = clipId.toStdString();
    const auto seq = state->view.sequence;
    if (!seq.find(id))
        return fail("Select a clip to extend.");
    run("Extending clip locally", true,
        [this, id, target, atStart, extraFrames, videoMode, ripple, seq,
         library = state->view.library, sources = state->sources,
         engine = mediaEngine()](Workspace& w, const Work& work) mutable {
            auto next = commitClipExtension(w, engine, seq, library, sources, id, {}, target,
                                            atStart, extraFrames, videoMode, ripple, work);
            return [this, next = std::move(next)]() mutable {
                publish(std::move(next));
                emit notice("Extended clip footage");
            };
        });
}

void Studio::applyClipExtension(const QString& clipId, const QString& takeId, int target,
                                bool atStart, int extraFrames, bool ripple) {
    if (!ready() || readOnly() || busy())
        return;
    const auto id = clipId.toStdString();
    const auto seq = state->view.sequence;
    if (!seq.find(id))
        return fail("Select a clip to extend.");
    const QString takePath = production->takeFile(takeId);
    const QString routeId = production->takeRoute(takeId);
    run("Stitching AI extension", true,
        [this, id, takePath, routeId, target, atStart, extraFrames, ripple, seq,
         library = state->view.library, sources = state->sources,
         engine = mediaEngine()](Workspace& w, const Work& work) mutable {
            auto next = commitClipExtension(w, engine, seq, library, sources, id, takePath, target,
                                            atStart, extraFrames, 0, ripple, work);
            QString newSrcId;
            if (const auto* updated = next.view.sequence.find(id))
                newSrcId = QString::fromStdString(updated->source.id);
            const int grown = next.view.sequence.find(id)->lead().range.size() -
                              seq.get(id).lead().range.size();
            return [this, next = std::move(next), newSrcId, routeId, grown]() mutable {
                if (!newSrcId.isEmpty() && !routeId.isEmpty() && routeId != "import")
                    production->rememberClipRoute(newSrcId, routeId);
                publish(std::move(next));
                emit notice(QString("AI extension joined where the motion continues  ·  %1 s added")
                                .arg(grown / fps(), 0, 'f', 1));
            };
        });
}

QString Film::takeFile(const QString& takeId) const {
    const auto& take = book.take(takeId);
    return creative::takePath(folder, take.digest, take.suffix);
}

QString Film::takeRoute(const QString& takeId) const {
    const auto it = std::ranges::find(book.takes, takeId, &creative::Take::id);
    return it != book.takes.end() ? it->route : QString();
}

void Film::rememberClipRoute(const QString& sourceId, const QString& routeId) {
    if (!sourceId.isEmpty() && !routeId.isEmpty() && routeId != "import")
        clipOriginRoutes.insert(sourceId, routeId);
}

QVariantList Film::extensionModels(int target, const QString& clipId, bool atStart) const {
    if (target == 1)
        return choices("sound");
    double clipSeconds = 0.0;
    if (!clipId.isEmpty() && editor.state) {
        if (const auto* clip = editor.state->view.sequence.find(clipId.toStdString());
            clip && clip->picture)
            clipSeconds = clip->picture->range.size() / std::max(1.0, editor.fps());
    }
    const bool allowContinue = !atStart && (clipId.isEmpty() || clipSeconds >= 4.0);
    QVariantList result;
    if (allowContinue) {
        for (const auto& r : providers::continuationCatalog()) {
            if (!available(r))
                continue;
            result.append(modelRow(r));
        }
    }
    for (const auto& entry : choices("motion")) {
        const auto m = entry.toMap();
        if (m["referenceMode"].toString() == "start" || m["id"].toString() == "local.story")
            result.append(entry);
    }
    return result;
}

namespace {
QString familyExtensionRoute(const QString& originRoute, bool allowContinue) {
    if (originRoute == "fal.muse2" || originRoute == "fal.muse2-start" ||
        originRoute == "fal.muse2-continue")
        return allowContinue ? QStringLiteral("fal.muse2-continue") : QStringLiteral("fal.muse2-start");
    static const QHash<QString, QString> map{
        {"fal.kling", "fal.animate"},
        {"fal.animate", "fal.animate"},
        {"fal.kling-pro", "fal.kling-pro-start"},
        {"fal.kling-pro-start", "fal.kling-pro-start"},
        {"fal.kling4", "fal.kling4-start"},
        {"fal.kling4-start", "fal.kling4-start"},
        {"fal.kling4-reference", "fal.kling4-start"},
        {"fal.ltx", "fal.ltx-start"},
        {"fal.ltx-start", "fal.ltx-start"},
        {"fal.wan3", "fal.wan3-start"},
        {"fal.wan3-start", "fal.wan3-start"},
        {"fal.wan", "fal.wan-start"},
        {"fal.wan-start", "fal.wan-start"},
        {"fal.wan-reference", "fal.wan-start"},
        {"fal.wan-reference-hd", "fal.wan-start"},
        {"fal.veo", "fal.veo-start"},
        {"fal.veo-start", "fal.veo-start"},
        {"fal.veo-fast", "fal.veo-fast-start"},
        {"fal.veo-fast-start", "fal.veo-fast-start"},
        {"fal.veo-lite", "fal.veo-lite-start"},
        {"fal.veo-lite-start", "fal.veo-lite-start"},
        {"higgs.pix", "higgs.animate"},
        {"higgs.animate", "higgs.animate"},
        {"runway.gen45", "runway.animate"},
        {"runway.animate", "runway.animate"},
        {"runway.turbo", "runway.turbo"},
        {"runway.veo", "runway.veo-start"},
        {"runway.veo-start", "runway.veo-start"},
        {"runway.veo-fast", "runway.veo-fast-start"},
        {"runway.veo-fast-start", "runway.veo-fast-start"},
        {"runway.h3", "runway.h3-start"},
        {"runway.h3-start", "runway.h3-start"},
        {"replicate.seedance", "replicate.seedance-start"},
        {"replicate.seedance-start", "replicate.seedance-start"},
        {"replicate.seedance-reference", "replicate.seedance-start"},
        {"replicate.fast", "replicate.fast-start"},
        {"replicate.fast-start", "replicate.fast-start"},
        {"replicate.pro", "replicate.pro-start"},
        {"replicate.pro-start", "replicate.pro-start"}};
    return map.value(originRoute, originRoute);
}

int clipInputSeconds(const Sequence& seq, const Clip* clip) {
    if (!clip || !clip->picture)
        return 0;
    const double secs = clip->picture->range.size() / std::max(1.0, seq.rate.fps());
    return std::clamp(int(std::lround(secs)), 0, 30);
}

void extractContinuationMp4(const QString& srcPath, const MediaFile& srcFile, int srcFirst,
                            int srcEnd, const QString& outPath, const Work& work) {
    const double fps = std::max(1.0, srcFile.source.rate.fps());
    const int maxFrames = int(std::floor(30.0 * fps));
    const int startFrame = std::max(srcFirst, srcEnd - maxFrames);
    const double startSec = std::max(0.0, double(startFrame) / fps);
    const double durSec = std::max(0.1, std::min(30.0, double(srcEnd - startFrame) / fps));
    QStringList args{"-nostdin", "-hide_banner", "-v", "error", "-y",
                     "-ss", QString::number(startSec, 'f', 3),
                     "-i", srcPath,
                     "-t", QString::number(durSec, 'f', 3),
                     "-vf", "scale='min(1280,iw)':'min(720,ih)':force_original_aspect_ratio=decrease,"
                            "pad=ceil(iw/2)*2:ceil(ih/2)*2,setsar=1,format=yuv420p",
                     "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p"};
    if (srcFile.source.hasAudio)
        args << "-c:a" << "aac" << "-b:a" << "128k" << "-ar" << "48000" << "-ac" << "2";
    else
        args << "-an";
    args << "-movflags" << "+faststart" << outPath;
    QProcess proc;
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(media::encoder(), args);
    ensure(proc.waitForStarted(5000), "Could not start the local video processor.");
    QElapsedTimer timer;
    timer.start();
    while (proc.state() != QProcess::NotRunning) {
        if (work.cancelled && work.cancelled->load()) {
            proc.kill();
            proc.waitForFinished(3000);
            work.check();
        }
        proc.waitForFinished(100);
        ensure(timer.elapsed() < 120000, "Timed out preparing the clip for continuation.");
    }
    ensure(proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0,
           "Could not prepare this clip for continuation.");
}
} // namespace

QVariantMap Film::preferredExtensionModel(const QString& clipId, int target, bool atStart) const {
    const auto opts = extensionModels(target, clipId, atStart);
    double clipSeconds = 0.0;
    QString originRoute;
    if (editor.state && !clipId.isEmpty()) {
        if (const auto* clip = editor.state->view.sequence.find(clipId.toStdString())) {
            if (clip->picture)
                clipSeconds = clip->picture->range.size() / std::max(1.0, editor.fps());
            const QString srcId = QString::fromStdString(clip->source.id);
            originRoute = clipOriginRoutes.value(srcId);
            if (originRoute.isEmpty())
                if (const auto takes = shotTakes(*clip); !takes.isEmpty())
                    originRoute = takes.first().route;
        }
    }
    const bool allowContinue = !atStart && clipSeconds >= 4.0;
    const QString baseRoute = originRoute.isEmpty() ? defaults()["motion"].toString() : originRoute;
    const QString wanted =
        baseRoute.isEmpty() ? QString() : familyExtensionRoute(baseRoute, allowContinue);
    QString chosenId;
    bool matched = false;
    if (!wanted.isEmpty()) {
        for (const auto& entry : opts) {
            const auto m = entry.toMap();
            if (m["id"].toString() == wanted) {
                chosenId = wanted;
                matched = !originRoute.isEmpty();
                break;
            }
        }
    }
    if (chosenId.isEmpty() && !baseRoute.isEmpty() &&
        (baseRoute == "fal.muse2" || baseRoute == "fal.muse2-start" ||
         baseRoute == "fal.muse2-continue")) {
        for (const auto& entry : opts) {
            const auto m = entry.toMap();
            if (m["id"].toString() == "fal.muse2-start") {
                chosenId = "fal.muse2-start";
                matched = !originRoute.isEmpty();
                break;
            }
        }
    }
    if (chosenId.isEmpty()) {
        for (const auto& entry : opts) {
            const auto m = entry.toMap();
            if (m["online"].toBool()) {
                chosenId = m["id"].toString();
                break;
            }
        }
    }
    if (chosenId.isEmpty() && !opts.isEmpty())
        chosenId = opts.first().toMap()["id"].toString();

    QString originName;
    if (!originRoute.isEmpty()) {
        try {
            originName = providers::route(originRoute).name;
        } catch (const std::exception&) {
            originName = originRoute;
        }
    }
    return {{"routeId", chosenId},
            {"originRoute", originRoute},
            {"originName", originName},
            {"matched", matched},
            {"clipSeconds", clipSeconds}};
}

QVariantMap Film::estimateExtension(const QString& routeId, const QString& clipId, int seconds,
                                    bool sound) const {
    if (routeId.isEmpty())
        return {};
    try {
        const auto& r = providers::route(routeId);
        const int snapped = snapDuration(r, seconds);
        providers::Request req;
        req.route = routeId;
        req.seconds = snapped;
        req.nativeAudio = sound && r.audioToggle();
        int inputSec = 0;
        if (r.referenceMode == providers::ReferenceMode::VideoContinue && editor.state &&
            !clipId.isEmpty()) {
            const auto* clip = editor.state->view.sequence.find(clipId.toStdString());
            inputSec = std::max(4, clipInputSeconds(editor.state->view.sequence, clip));
            req.model = QString::fromUtf8(
                QJsonDocument(QJsonObject{{"inputSeconds", inputSec}}).toJson(QJsonDocument::Compact));
        }
        const auto total = providers::quote(req);
        const auto exposure = queue.exposure();
        QString issue = queue.issue;
        const auto needed = exposure.settled + exposure.reserved + total;
        const auto cap = limit();
        const bool unknown = total < 0 || exposure.unknown;
        const bool blocked = r.api() && cap >= 0 && (unknown || needed > cap);
        if (!available(r))
            issue = "Check your connection first.";
        else if (blocked)
            issue = unknown    ? "Price unknown. Choose a priced model or a free preview."
                    : cap == 0 ? "Free only. Set a project limit or switch to a local model."
                               : "Over the project limit. Change the budget or model.";
        return {{"price", r.subscription() ? QString("Plan usage") : providers::amount(total)},
                {"issue", issue},
                {"snappedSeconds", snapped},
                {"inputSeconds", inputSec},
                {"cost", total}};
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}

void Film::planClipExtension(const QString& clipId, int target, bool atStart, int seconds,
                             const QString& routeId, const QString& prompt, bool nativeAudio,
                             bool emptyOpening) {
    if (!editor.ready() || editor.readOnly() || editor.busy())
        return;
    try {
        const auto& seq = editor.state->view.sequence;
        const auto* clip = seq.find(clipId.toStdString());
        ensure(clip, "Select a clip to extend.");
        ensure(!routeId.isEmpty(), "Choose an extension model first.");
        const auto& r = providers::route(routeId);
        const int validSec = snapDuration(r, seconds);
        const int reqFrames = std::max(1, int(std::lround(validSec * editor.fps())));
        const QString title = QString::fromStdString(
            clip->label.empty() ? editor.state->view.library.at(clip->source.id).name : clip->label);
        const QString cleanPrompt =
            target != 1 && atStart        ? creative::leadInOrder(prompt, emptyOpening)
            : !prompt.trimmed().isEmpty() ? prompt.trimmed()
            : target == 1 ? QString("Seamless ambient audio continuation matching the scene")
                          : QString("Smooth natural continuation of this shot");

        if (target == 1) {
            ensure(clip->sound.has_value() && r.task == providers::Task::Sound,
                   "Choose a sound model for audio extension.");
            auto req = providers::audio(title, cleanPrompt, validSec, routeId,
                                        int(book.takes.size()) + 1);
            pendingExtension = ClipExtension{clipId, editor.sequenceId(), target, atStart, reqFrames};
            showRequest(req);
            return;
        }

        if (r.referenceMode == providers::ReferenceMode::VideoContinue) {
            ensure(clip->picture.has_value() && !atStart,
                   "Continue video extends the end of a video clip.");
            const double clipSecs = clip->picture->range.size() / std::max(1.0, editor.fps());
            ensure(clipSecs >= 4.0,
                   "Continue video needs a clip at least 4 seconds long. Use Start image mode instead.");
            const int inputSec = std::clamp(int(std::lround(clipSecs)), 4, 30);
            const auto& vFile = editor.state->view.library.at(clip->source.id);
            const QString vPath = editor.mediaEngine().sourcePath(folder, vFile);
            const int srcFirst = clip->frameAt(clip->picture->range.first, seq.rate);
            const int srcEnd =
                std::min(vFile.source.frames, clip->frameAt(clip->picture->range.end - 1, seq.rate) + 1);
            const QString aspect =
                r.aspectRatios.contains(book.aspectRatio) ? book.aspectRatio : r.aspectRatios.first();
            const QString srcId = QString::fromStdString(clip->source.id);
            clipOriginRoutes.insert(srcId, routeId);
            editor.run(
                "Preparing clip for continuation", true,
                [this, vPath, vFile, srcFirst, srcEnd, projFolder = folder, clipId, target, atStart,
                 reqFrames, routeId, aspect, validSec, inputSec, title, cleanPrompt](
                    Workspace&, const Work& work) {
                    QTemporaryDir stage;
                    ensure(stage.isValid(), "Cannot stage continuation clip.");
                    const QString outMp4 = stage.filePath("continue.mp4");
                    extractContinuationMp4(vPath, vFile, srcFirst, srcEnd, outMp4, work);
                    const QString digest = QString::fromStdString(media::hashFile(outMp4, work));
                    const QString dest = projFolder + "/Assets/" + digest + ".mp4";
                    QDir().mkpath(projFolder + "/Assets");
                    if (!QFileInfo::exists(dest))
                        media::publish(outMp4, dest);
                    return [this, clipId, target, atStart, reqFrames, routeId, aspect, validSec,
                            inputSec, digest, title, cleanPrompt] {
                        try {
                            providers::Request req;
                            req.route = routeId;
                            req.title = title + " · cont";
                            req.prompt = cleanPrompt;
                            req.seconds = validSec;
                            req.seed = int(book.takes.size()) + 1;
                            req.aspectRatio = aspect == "16:9" ? QString() : aspect;
                            req.model = QString::fromUtf8(
                                QJsonDocument(QJsonObject{{"video", digest}, {"inputSeconds", inputSec}})
                                    .toJson(QJsonDocument::Compact));
                            pendingExtension =
                                ClipExtension{clipId, editor.sequenceId(), target, atStart, reqFrames};
                            showRequest(req);
                        } catch (const std::exception& e) {
                            editor.fail(QString::fromUtf8(e.what()));
                        }
                    };
                });
            return;
        }

        ensure(clip->picture.has_value() && r.task == providers::Task::Motion,
               "Choose a start-frame video model to extend footage.");
        const int seqFrame = atStart ? clip->picture->range.first : clip->picture->range.end - 1;
        const auto preview = editor.preview(QString::fromStdString(clip->source.id));
        ensure(preview != nullptr, "Preview unavailable for this clip.");
        const QImage raw = preview->frame(clip->frameAt(seqFrame, editor.rate()));
        const QImage edge = fitEdgeFrame(raw);
        ensure(!edge.isNull(), "Could not capture the clip edge frame.");
        const QString digest = creative::storeReference(folder, edge);
        const QString aspect =
            r.aspectRatios.contains(book.aspectRatio) ? book.aspectRatio : r.aspectRatios.first();

        mutate(
            [digest, title, cleanPrompt, validSec](creative::Book& b, Project&) {
                const QString assetName = uniqueAssetName(b, title + " frame");
                const auto assetId = b.addAsset("Set", assetName, "Edge frame for extension");
                const auto viewId = b.offer(assetId, "Wide", digest, "Timeline");
                b.approve(viewId);
                const auto alias = b.asset(assetId).alias;
                b.saveShot({}, title + " · ext", cleanPrompt + "\n@" + alias + ".wide", validSec,
                           {});
            },
            [this, clipId, target, atStart, reqFrames, routeId, aspect, nativeAudio] {
                try {
                    const auto& card = book.shots.last();
                    auto req = providers::motion(card, routeId, int(book.takes.size()) + 1, aspect);
                    req.nativeAudio = nativeAudio && providers::route(routeId).audioToggle();
                    pendingExtension =
                        ClipExtension{clipId, editor.sequenceId(), target, atStart, reqFrames};
                    showRequest(req);
                } catch (const std::exception& e) {
                    editor.fail(QString::fromUtf8(e.what()));
                }
            });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
} // namespace aureon::desktop

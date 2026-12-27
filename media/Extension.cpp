#include "Extension.hpp"
#include "Codec.hpp"
#include "Filters.hpp"
#include "Seam.hpp"
#include "Sound.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::media {
namespace {
QByteArray decodePcm(const QString& path, const Info& info, Sample startSample, Sample endSample,
                     const QTemporaryDir& scratch, const QString& tag, const Work& work) {
    const Sample count = endSample - startSample;
    if (!info.hasAudio || count <= 0)
        return QByteArray(std::max<Sample>(0, count) * 4, 0);
    const QString raw = scratch.filePath(tag + ".pcm");
    QStringList args = audioArgs(info, startSample, endSample);
    args << "-vn" << "-f" << "s16le" << raw;
    transcode(path, args, count, work);
    QFile file(raw);
    ensure(file.open(QIODevice::ReadOnly), "Could not read decoded audio.");
    QByteArray pcm = file.readAll();
    if (pcm.size() < count * 4)
        pcm.append(QByteArray(count * 4 - pcm.size(), 0));
    else if (pcm.size() > count * 4)
        pcm.truncate(count * 4);
    return pcm;
}

void encodeJoined(const QString& origPath, const Info& origInfo, int keepStart, int keepEnd,
                  const QString& extVideoPath, int extraFrames, bool atStart,
                  const QString& pcmPath, const QString& destination, const Work& work) {
    const int w = origInfo.width + origInfo.width % 2;
    const int h = origInfo.height + origInfo.height % 2;
    const QString rateStr = QString("%1/%2").arg(origInfo.rate.numerator()).arg(origInfo.rate.denominator());
    const QString base = normVideoFilter(origInfo, w, h);
    const QString origTrim =
        QString("[0:v]%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS[vorig];")
            .arg(base)
            .arg(keepStart)
            .arg(keepEnd);
    const QString extTrim =
        QString("[1:v]setpts=PTS-STARTPTS,fps=%1,scale=%2:%3,setsar=1,format=bgra,"
                "trim=start_frame=0:end_frame=%4,setpts=PTS-STARTPTS[vext];")
            .arg(rateStr)
            .arg(w)
            .arg(h)
            .arg(extraFrames);
    const QString concat = atStart ? QString("[vext][vorig]concat=n=2:v=1:a=0,")
                                   : QString("[vorig][vext]concat=n=2:v=1:a=0,");
    const QString tail = finishFilter(origInfo.rate) + "[vout]";

    QTemporaryDir stage(QFileInfo(destination).absolutePath() + "/extend-XXXXXX");
    ensure(stage.isValid(), "Cannot stage the extended clip.");
    const QString staged = stage.filePath("extended." + QFileInfo(destination).suffix());
    QStringList args = inputArgs(origPath) + inputArgs(extVideoPath);
    if (!pcmPath.isEmpty())
        args << "-f" << "s16le" << "-ar" << "48000" << "-ac" << "2" << "-i" << pcmPath;
    args << "-filter_complex" << (origTrim + extTrim + concat + tail) << "-map" << "[vout]";
    if (!pcmPath.isEmpty())
        args << "-map" << "2:a" << "-c:a" << "pcm_s16le";
    else
        args << "-an";
    args << finishArgs((keepEnd - keepStart) + extraFrames) << staged;
    runFfmpeg(args, work, "Could not encode the extended video clip.");
    work.check();
    publish(staged, destination);
}
} // namespace

void runFfmpeg(const QStringList& args, const Work& work, const QString& error) {
    QProcess proc;
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(encoder(), QStringList{"-nostdin", "-hide_banner", "-v", "error", "-y"} + args);
    ensure(proc.waitForStarted(5000), "Could not start the local video processor.");
    QElapsedTimer timer;
    timer.start();
    while (proc.state() != QProcess::NotRunning) {
        if (work.cancelled->load()) {
            proc.kill();
            proc.waitForFinished(3000);
            work.check();
        }
        proc.waitForFinished(100);
        ensure(timer.elapsed() < 120000, "Timed out extending clip footage.");
    }
    ensure(proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0, error);
}

QString normVideoFilter(const Info& info, int w, int h) {
    const QString matrix = info.inputMatrix.isEmpty() ? QStringLiteral("bt709") : info.inputMatrix;
    const QString range = info.fullRange || !info.transfer.isEmpty() ? QStringLiteral("full")
                                                                     : QStringLiteral("limited");
    return QString("setpts=PTS-STARTPTS,fps=%1/%2,scale=%3:%4:force_original_aspect_ratio=increase:"
                   "in_color_matrix=%5:in_range=%6:out_color_matrix=bt709:out_range=full,"
                   "crop=%3:%4,setsar=1,format=bgra")
        .arg(info.rate.numerator())
        .arg(info.rate.denominator())
        .arg(w)
        .arg(h)
        .arg(matrix, range);
}

QString colorTags() {
    return QStringLiteral("scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,setparams="
                          "color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv");
}
QString finishFilter(const Rate& rate) {
    return QString("fps=%1/%2,").arg(rate.numerator()).arg(rate.denominator()) + colorTags();
}
QStringList finishArgs(int frames) {
    return {"-c:v",         "libx264", "-crf",
            "15",           "-preset", "veryfast",
            "-g",           "24",      "-colorspace",
            "bt709",        "-color_trc", "bt709",
            "-color_primaries", "bt709", "-color_range",
            "tv",           "-movflags", "+faststart",
            "-frames:v",    QString::number(frames)};
}
QStringList draftArgs() {
    return {"-c:v", "libx264", "-crf", "8", "-preset", "veryfast", "-pix_fmt", "yuv444p"};
}

Strip readStrip(const QString& path, const Info& info, Span frames, const Work& work) {
    QTemporaryDir scratch;
    ensure(scratch.isValid(), "Cannot create temporary storage to compare motion.");
    const auto raw = scratch.filePath("strip.rgb");
    const auto filter = QString("%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS,"
                                "scale=%4:%5:flags=area,format=rgb24")
                            .arg(normVideoFilter(info, info.width, info.height))
                            .arg(frames.first)
                            .arg(frames.end)
                            .arg(stripWidth)
                            .arg(stripHeight);
    runFfmpeg(inputArgs(path) + QStringList{"-an", "-vf", filter, "-frames:v",
                                            QString::number(frames.size()), "-f", "rawvideo", raw},
              work, "Could not compare the motion in this footage.");
    QFile file(raw);
    ensure(file.open(QIODevice::ReadOnly), "Could not read the compared frames.");
    Strip strip;
    constexpr int bytes = stripWidth * stripHeight * 3;
    for (auto frame = file.read(bytes); frame.size() == bytes; frame = file.read(bytes))
        strip.append(frame);
    return strip;
}

void extendVideoLocally(const QString& sourcePath, const MediaFile& file, int clipFirst, int clipEnd,
                        int extraFrames, bool atStart, LocalVideoExtend mode, bool extendSound,
                        const QString& destination, const Work& work) {
    work.check();
    ensure(extraFrames >= 1 && extraFrames <= 120 * 60, "Choose a valid extension length.");
    const Info info = parseInfo(probe(sourcePath, false, work), &file);
    ensure(!info.audioOnly, "Use audio extension for sound-only clips.");
    ensure(clipFirst >= 0 && clipEnd > clipFirst && clipEnd <= info.frames,
           "Invalid clip range for extension.");
    const int keepStart = atStart ? clipFirst : 0;
    const int keepEnd = atStart ? info.frames : clipEnd;
    const int w = info.width + info.width % 2;
    const int h = info.height + info.height % 2;
    const QString rateStr = QString("%1/%2").arg(info.rate.numerator()).arg(info.rate.denominator());

    QTemporaryDir scratch(QFileInfo(destination).absolutePath() + "/extwork-XXXXXX");
    ensure(scratch.isValid(), "Cannot create temporary storage for extension.");
    const QString extPath = scratch.filePath("ext.mov");

    const QString base = normVideoFilter(info, w, h);
    if (mode == LocalVideoExtend::Hold) {
        const int edgeFrame = atStart ? clipFirst : clipEnd - 1;
        const QString vf =
            QString("%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS,"
                    "tpad=stop_mode=clone:stop=%4,trim=start_frame=0:end_frame=%5,setpts=PTS-STARTPTS")
                .arg(base)
                .arg(edgeFrame)
                .arg(edgeFrame + 1)
                .arg(extraFrames)
                .arg(extraFrames);
        runFfmpeg(inputArgs(sourcePath) + QStringList{"-an", "-vf", vf, "-c:v", "libx264", "-crf",
                                                      "15", "-preset", "veryfast", "-pix_fmt",
                                                      "yuv420p", "-frames:v",
                                                      QString::number(extraFrames), extPath},
                  work, "Could not hold the edge frame.");
    } else {
        const int maxWin = std::max(12, int(std::lround(info.rate.fps() * 1.5)));
        const int winLen = std::clamp(clipEnd - clipFirst, 2, maxWin);
        const int winStart = atStart ? clipFirst : std::max(0, clipEnd - winLen);
        const int winEnd = atStart ? std::min(info.frames, clipFirst + winLen) : clipEnd;
        const int actualWin = std::max(2, winEnd - winStart);
        const double stretch = double(actualWin + extraFrames) / double(actualWin);
        const QString vf =
            QString("%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS%4,"
                    "setpts=%5*PTS,minterpolate=fps=%6:mi_mode=mci:mc_mode=aobmc:vsbmc=1,"
                    "tpad=stop_mode=clone:stop=2,trim=start_frame=%7:end_frame=%8,setpts=PTS-STARTPTS%9")
                .arg(base)
                .arg(winStart)
                .arg(winEnd)
                .arg(atStart ? ",reverse" : "")
                .arg(stretch, 0, 'f', 6)
                .arg(rateStr)
                .arg(actualWin)
                .arg(actualWin + extraFrames)
                .arg(atStart ? ",reverse" : "");
        runFfmpeg(inputArgs(sourcePath) + QStringList{"-an", "-vf", vf, "-c:v", "libx264", "-crf",
                                                      "15", "-preset", "veryfast", "-pix_fmt",
                                                      "yuv420p", "-frames:v",
                                                      QString::number(extraFrames), extPath},
                  work, "Could not synthesize motion frames.");
    }

    QString pcmPath;
    if (info.hasAudio) {
        const int keepFrames = keepEnd - keepStart;
        const Sample origStart = info.rate.sampleAt(keepStart);
        const Sample origEnd = info.rate.sampleAt(keepEnd);
        const Sample extraSamples = info.rate.sampleAt(keepFrames + extraFrames) - (origEnd - origStart);
        const QByteArray origPcm = decodePcm(sourcePath, info, origStart, origEnd, scratch, "orig", work);
        QByteArray joined;
        if (extendSound)
            joined = extendAudio(origPcm, extraSamples, atStart, work);
        else {
            const QByteArray silence(extraSamples * 4, 0);
            joined = atStart ? (silence + origPcm) : (origPcm + silence);
        }
        pcmPath = scratch.filePath("joined.pcm");
        QFile outPcm(pcmPath);
        ensure(outPcm.open(QIODevice::WriteOnly) && outPcm.write(joined) == joined.size() &&
                   outPcm.flush(),
               "Could not write extended audio track.");
    }
    encodeJoined(sourcePath, info, keepStart, keepEnd, extPath, extraFrames, atStart, pcmPath,
                 destination, work);
}

namespace {
QString colorFilter(const std::array<ChannelMatch, 3>& color) {
    if (std::ranges::all_of(color, [](const auto& c) { return c.gain == 1 && c.offset == 0; }))
        return {};
    const auto curve = [&](size_t channel) {
        return QString("clip(val*%1+%2,0,255)")
            .arg(color[channel].gain, 0, 'f', 4)
            .arg(color[channel].offset, 0, 'f', 2);
    };
    return QString(",lutrgb=r='%1':g='%2':b='%3'").arg(curve(0), curve(1), curve(2));
}
// Compare the shot's edge with the take, running outward from the join.
Seam joinWith(const QString& origPath, const Info& original, Span kept, const QString& takePath,
              const Info& take, bool atStart, const Work& work) {
    constexpr int around = 24;
    auto edge = atStart ? readStrip(origPath, original,
                                    {kept.first, std::min(kept.end, kept.first + around)}, work)
                        : readStrip(origPath, original,
                                    {std::max(kept.first, kept.end - around), kept.end}, work);
    if (atStart)
        std::ranges::reverse(edge);
    return motionSeam(edge, readStrip(takePath, take, {0, std::min(take.frames, around)}, work));
}
} // namespace

int stitchVideoExtension(const QString& origPath, const MediaFile& origFile, int clipFirst,
                         int clipEnd, const QString& takePath, int wantedFrames, bool atStart,
                         bool includeAudio, const QString& destination, const Work& work) {
    work.check();
    ensure(wantedFrames >= 1 && wantedFrames <= 120 * 60, "Choose a valid extension length.");
    const Info origInfo = parseInfo(probe(origPath, false, work), &origFile);
    const Info takeInfo = parseInfo(probe(takePath, false, work));
    ensure(!origInfo.audioOnly && !takeInfo.audioOnly,
           "Choose a video continuation take to stitch.");
    ensure(clipFirst >= 0 && clipEnd > clipFirst && clipEnd <= origInfo.frames,
           "Invalid clip range for stitching.");
    const int keepStart = atStart ? clipFirst : 0;
    const int keepEnd = atStart ? origInfo.frames : clipEnd;
    const int w = origInfo.width + origInfo.width % 2;
    const int h = origInfo.height + origInfo.height % 2;

    QTemporaryDir scratch(QFileInfo(destination).absolutePath() + "/stitch-XXXXXX");
    ensure(scratch.isValid(), "Cannot create temporary storage for stitching.");
    const QString extPath = scratch.filePath("ext.mov");
    // Models often replay a few frames before they carry on. Join at the first new moment.
    const auto seam =
        joinWith(origPath, origInfo, {clipFirst, clipEnd}, takePath, takeInfo, atStart, work);
    const int available = std::max(1, int((takeInfo.frames - seam.skip) * origInfo.rate.fps() /
                                              takeInfo.rate.fps() + 1e-6));
    const int extraFrames = std::min(wantedFrames, available);
    const QString vf = QString("%1%2,trim=start_frame=%3,setpts=PTS-STARTPTS,fps=%4/%5,"
                               "trim=start_frame=0:end_frame=%6,setpts=PTS-STARTPTS%7")
                           .arg(normVideoFilter(takeInfo, w, h), colorFilter(seam.color))
                           .arg(seam.skip)
                           .arg(origInfo.rate.numerator())
                           .arg(origInfo.rate.denominator())
                           .arg(extraFrames)
                           .arg(atStart ? ",reverse" : "");
    runFfmpeg(inputArgs(takePath) + QStringList{"-an", "-vf", vf, "-c:v", "libx264", "-crf", "15",
                                                "-preset", "veryfast", "-pix_fmt", "yuv420p",
                                                "-frames:v", QString::number(extraFrames), extPath},
              work, "Could not conform the continuation clip.");

    QString pcmPath;
    if (origInfo.hasAudio) {
        const int keepFrames = keepEnd - keepStart;
        const Sample origStart = origInfo.rate.sampleAt(keepStart);
        const Sample origEnd = origInfo.rate.sampleAt(keepEnd);
        const Sample extraSamples =
            origInfo.rate.sampleAt(keepFrames + extraFrames) - (origEnd - origStart);
        const QByteArray origPcm =
            decodePcm(origPath, origInfo, origStart, origEnd, scratch, "orig", work);
        QByteArray joined;
        if (includeAudio && takeInfo.hasAudio) {
            const Sample takeSamples = takeInfo.rate.sampleAt(takeInfo.frames);
            const Sample takeStart = atStart ? 0 : takeInfo.rate.sampleAt(seam.skip);
            const QByteArray takePcm =
                decodePcm(takePath, takeInfo, takeStart, takeSamples, scratch, "take", work);
            joined = stitchAudioExtension(origPcm, takePcm, extraSamples, atStart);
        } else if (includeAudio) {
            joined = extendAudio(origPcm, extraSamples, atStart, work);
        } else {
            const QByteArray silence(extraSamples * 4, 0);
            joined = atStart ? (silence + origPcm) : (origPcm + silence);
        }
        pcmPath = scratch.filePath("joined.pcm");
        QFile outPcm(pcmPath);
        ensure(outPcm.open(QIODevice::WriteOnly) && outPcm.write(joined) == joined.size() &&
                   outPcm.flush(),
               "Could not write stitched audio track.");
    }
    encodeJoined(origPath, origInfo, keepStart, keepEnd, extPath, extraFrames, atStart, pcmPath,
                 destination, work);
    return extraFrames;
}
} // namespace aureon::media

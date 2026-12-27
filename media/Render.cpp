#include "Codec.hpp"
#include "Composition.hpp"
#include <QDir>
#include <QJsonArray>
#include <QTemporaryDir>
#include <numeric>

namespace aureon::media {
namespace {
struct Output {
    QString container;
    QString audioCodec;
};
Output validateRequest(const Render& job, const QString& original) {
    const auto& plan = job.plan;
    ensure(job.file.source == plan.source && plan.frames.first >= 0 &&
               plan.frames.end <= plan.source.frames && plan.frames.first < plan.frames.end,
           "The chosen range no longer matches the source.");
    const QFileInfo target(job.destination);
    ensure(target.isAbsolute() && target.dir().exists(), "Choose an existing destination folder.");
    ensure(target != QFileInfo(original), "Cannot export over the original movie.");
    ensure(!target.exists() && !target.isSymLink(), "That movie already exists. Choose a new name.");
    const auto ext = target.suffix().toLower();
    ensure(ext == "mov" || ext == "mp4", "Save the finished movie with a .mov or .mp4 extension.");
    const auto conservativeBytes = qint64(job.file.width) * job.file.height * plan.frames.size() / 5;
    checkSpace(target.absolutePath(), conservativeBytes + plan.audioSize() * 4);
    return {ext, ext == "mov" ? "pcm_s16le" : "aac"};
}
QStringList encodeArgs(const Info& info, const Output& format, const QString& destination) {
    QStringList outputs;
    if (info.hasAudio) {
        outputs << "-c:a" << format.audioCodec;
        if (format.audioCodec == "aac")
            outputs << "-b:a" << "192k";
    }
    const auto timescale = std::lcm<qint64, qint64>(info.rate.numerator(), sampleRate);
    outputs << "-map_metadata" << "-1" << "-map_chapters" << "-1" << "-c:v" << "libx264" << "-preset"
            << "veryfast"
            << "-threads:v" << "4" << "-crf" << "15" << "-colorspace" << "bt709" << "-color_primaries"
            << "bt709"
            << "-color_trc" << "bt709" << "-color_range" << "tv" << "-movflags"
            << "+faststart+write_colr"
            << "-movie_timescale" << QString::number(timescale < 1000000000 ? timescale : sampleRate)
            << "-video_track_timescale" << QString::number(info.rate.numerator()) << "-f"
            << format.container << destination;
    return outputs;
}
void verifyRenderedMovie(const QString& path, const Info& source, const Plan& plan, const Output& format,
                         const Work& work) {
    const auto metadata = probe(path, true, work);
    const auto movie = parseInfo(metadata);
    const auto streams = metadata["streams"].toArray();
    const auto v = streams.first().toObject();
    ensure(movie.width == source.width + source.width % 2 &&
               movie.height == source.height + source.height % 2 && movie.videoCodec == "h264" &&
               movie.inputMatrix == "bt709" && !movie.assumeColor && !movie.fullRange &&
               movie.rate == source.rate && movie.hasAudio == source.hasAudio &&
               v["start_pts"].toInteger(-1) == 0 &&
               v["nb_read_frames"].toString().toInt() == plan.frames.size() &&
               v["duration_ts"].toInteger() == qint64(plan.frames.size()) * source.rate.denominator(),
           "Export verification failed. The picture timing, color or dimensions did not match.");
    if (!source.hasAudio)
        return;
    const auto a = streams.last().toObject();
    ensure(a["codec_name"] == format.audioCodec && a["channels"].toInt() == 2 &&
               a["sample_rate"] == "48000" && a["time_base"] == "1/48000" &&
               a["start_pts"].toInteger(-1) == 0 && a["duration_ts"].toInteger() == plan.audioSize() &&
               a["nb_read_frames"].toString().toInt() > 0,
           "Export verification failed. The sound did not match the requested sample range.");
}
} // namespace
Receipt Engine::render(const Render& job, const Work& work) const {
    work.check();
    const auto& plan = job.plan;
    const auto original = sourcePath(job.project, job.file);
    verifySource(job.file, original, work);
    const auto format = validateRequest(job, original);
    const auto info = inspect(original, work, &job.file);
    ensure(info.rate == plan.source.rate && info.frames == plan.source.frames &&
               info.hasAudio == plan.source.hasAudio && info.width == job.file.width &&
               info.height == job.file.height,
           "Reopen the project. The source format has changed.");
    QTemporaryDir staging(QFileInfo(job.destination).absolutePath() + "/Aureon-rendering-XXXXXX");
    ensure(staging.isValid(), "The destination folder is not writable.");
    const auto draft = staging.filePath("output." + format.container);
    const auto args = videoArgs(info, plan.frames, false) +
                      audioArgs(info, plan.audioStart(), plan.audioEnd()) +
                      encodeArgs(info, format, draft);
    transcode(original, args, plan.audioSize(), work);
    verifyRenderedMovie(draft, info, plan, format, work);
    verifySource(job.file, original, work);
    work.check();
    publish(draft, job.destination);
    return {plan.revision, plan.frames.size(), info.hasAudio ? plan.audioSize() : 0, job.destination};
}
Receipt Engine::renderCut(const Timeline& timeline, const QString& destination, const Work& work) const {
    auto plan = compile(timeline.sequence);
    const auto size = timeline.canvas();
    if (!plan.composite) {
        const auto& file = timeline.files.at(plan.source.id);
        if (size != QSize(file.width + file.width % 2, file.height + file.height % 2))
            plan = compile(timeline.sequence, true);
    }
    if (!plan.composite)
        return render({timeline.project, timeline.files.at(plan.source.id), plan, destination}, work);
    std::map<Id, QString> paths;
    auto registerSource = [&](const Source& src) {
        const auto& file = timeline.files.at(src.id);
        ensure(file.source == src, "The pinned clip does not match its source.");
        if (paths.contains(src.id))
            return;
        auto original = sourcePath(timeline.project, file);
        verifySource(file, original, work);
        ensure(QFileInfo(original) != QFileInfo(destination), "Cannot export over an original.");
        paths.emplace(src.id, original);
    };
    for (const auto& clip : timeline.sequence.clips) {
        registerSource(clip.source);
        if (clip.soundSource)
            registerSource(*clip.soundSource);
    }
    auto description = timeline.files.at(paths.begin()->first);
    description.source = plan.source;
    description.width = size.width();
    description.height = size.height();
    const auto format =
        validateRequest({timeline.project, description, plan, destination}, paths.begin()->second);
    Info profile{plan.source.rate,
                 plan.frames.size(),
                 size.width(),
                 size.height(),
                 plan.source.hasAudio,
                 false,
                 false,
                 false,
                 0,
                 1,
                 {},
                 {},
                 {},
                 {}};
    QTemporaryDir staging(QFileInfo(destination).absolutePath() + "/Aureon-rendering-XXXXXX");
    ensure(staging.isValid(), "Choose a writable destination folder.");
    const auto draft = staging.filePath("output." + format.container);
    renderComposite(timeline, draft, encodeArgs(profile, format, draft), paths, work);
    verifyRenderedMovie(draft, profile, plan, format, work);
    for (const auto& [id, path] : paths)
        verifySource(timeline.files.at(id), path, work);
    work.check();
    publish(draft, destination);
    return {plan.revision, plan.frames.size(), profile.hasAudio ? plan.audioSize() : 0, destination};
}
} // namespace aureon::media

#include "Codec.hpp"
#include "Progress.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <filesystem>
#include <stdexcept>

namespace aureon::media {
void ensure(bool success, const QString& explanation) {
    if (!success)
        throw std::runtime_error(explanation.toStdString());
}
namespace {
QString mediaTool(const QString& name, const QString& configured) {
    const auto folder = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    const auto local = folder + "/" + name + ".exe";
#else
    const auto local = folder + "/" + name;
#endif
    if (QFileInfo(local).isExecutable())
        return local;
    ensure(QFileInfo(configured).isAbsolute() && QFileInfo(configured).isExecutable(),
           "This installation is missing " + name + ". Repair the installation to use media.");
    return configured;
}
} // namespace
QString encoder() {
    return mediaTool("ffmpeg", QStringLiteral(FFMPEG_PATH));
}
QString prober() {
    return mediaTool("ffprobe", QStringLiteral(FFPROBE_PATH));
}
void Work::check() const {
    ensure(!cancelled->load(), "Operation cancelled.");
}
void checkSpace(const QString& folder, qint64 needed) {
    std::error_code error;
    const auto space = std::filesystem::space(QFileInfo(folder).filesystemFilePath(), error);
    ensure(!error && QFileInfo(folder).isWritable(), "Choose a writable folder on a local drive.");
    ensure(space.available >= quint64(needed) + 32 * 1024 * 1024,
           "This location needs more free space.");
}
QStringList inputArgs(const QString& path) {
    QFileInfo input(path);
    ensure(input.isAbsolute() && input.isFile() && input.isReadable(),
           "Choose a readable local video file.");
    const auto ext = input.suffix().toLower();
    const bool mov = QStringList{"mov", "mp4", "m4v", "m4a", "3gp", "3g2"}.contains(ext);
    const bool audio = QStringList{"wav", "mp3", "flac", "ogg", "aac"}.contains(ext);
    const bool transport = QStringList{"mts", "m2ts", "ts"}.contains(ext);
    const bool matroska = ext == "webm" || ext == "mkv";
    ensure(mov || audio || transport || matroska || ext == "avi" || ext == "mxf",
           "Choose a local video or sound file.");
    // Pin the demuxer, disable nested MOV references and restrict libavformat to local files.
    QStringList args{"-protocol_whitelist", "file", "-f",
                     mov         ? "mov"
                     : transport ? "mpegts"
                     : matroska  ? "matroska"
                                 : ext};
    if (mov)
        args << "-enable_drefs" << "0" << "-use_absolute_path" << "0";
    return args << "-i" << input.absoluteFilePath();
}

namespace {
QByteArray run(const QString& program, const QStringList& args, const Work& work, Sample length,
               const QString& error) {
    work.check();
    QProcess process;
    process.setStandardInputFile(QProcess::nullDevice());
    process.start(program, args);
    ensure(process.waitForStarted(5000),
           "The local media tool could not start. Check the FFmpeg installation.");
    QElapsedTimer timer;
    timer.start();
    QByteArray out;
    Progress progress(length, work);
    const auto timeout = (length > 0 || args.contains("-count_frames")) ? 30 * 60 * 1000 : 30000;
    while (process.state() != QProcess::NotRunning) {
        process.waitForFinished(50);
        auto bytes = process.readAllStandardOutput();
        process.readAllStandardError(); // Never expose file metadata or command text as instructions.
        if (length > 0)
            progress.consume(bytes);
        else
            out += bytes;
        if (work.cancelled->load() || timer.elapsed() > timeout || out.size() > 2 * 1024 * 1024) {
            process.kill();
            process.waitForFinished(3000);
            work.check();
            throw std::runtime_error("The media operation exceeded its time or metadata limit.");
        }
    }
    work.check();
    ensure(process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0, error);
    return out;
}
} // namespace

QJsonObject probe(const QString& path, bool decode, const Work& work) {
    QStringList args{"-v",
                     "error",
                     "-of",
                     "json",
                     "-show_entries",
                     "stream=index,codec_type,codec_name,width,height,pix_fmt,field_order,r_frame_rate,"
                     "avg_frame_rate,"
                     "start_time,start_pts,duration_ts,duration,time_base,sample_aspect_ratio,nb_frames,"
                     "nb_read_frames,"
                     "color_range,color_space,color_transfer,color_primaries,channels,sample_rate:"
                     "stream_disposition=attached_pic:"
                     "stream_tags=duration,timecode:stream_side_data=rotation:format=duration"};
    if (decode)
        args << "-count_frames";
    auto json = run(prober(), args + inputArgs(path), work, 0,
                    "Cannot read this movie. Choose a supported local video.");
    const auto doc = QJsonDocument::fromJson(json);
    ensure(doc.isObject(), "Cannot read the video's stream information.");
    return doc.object();
}

void transcode(const QString& path, QStringList outputs, Sample length, const Work& work, double seek) {
    QStringList common{
        "-hide_banner",  "-nostdin", "-v",       "error", "-xerror",         "-n", "-progress", "pipe:1",
        "-stats_period", "0.20",     "-threads", "4",     "-filter_threads", "3",  "-copyts"};
    if (seek > 0)
        common << "-ss" << QString::number(seek, 'f', 8);
    run(encoder(), common + inputArgs(path) + outputs, work, length,
        "The video could not be processed. Check the file, codec support and available space.");
}
} // namespace aureon::media

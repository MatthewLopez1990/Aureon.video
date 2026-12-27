#include "Codec.hpp"
#include "Composition.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>
#include <utility>

namespace aureon::media {
namespace {
class Pipe {
  public:
    explicit Pipe(const QStringList& args) {
        process.setStandardErrorFile(QProcess::nullDevice());
        process.start(encoder(), QStringList{"-nostdin", "-hide_banner", "-v", "error", "-xerror",
                                             "-threads", "3", "-filter_threads", "3"} +
                                     args);
        ensure(process.waitForStarted(5000), "Could not start the local compositor.");
    }
    ~Pipe() {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(3000);
        }
    }
    void write(const QImage& picture, const Work& work) {
        // QProcess reads from this memory until the last byte is sent, even while it is being stopped.
        sending = picture;
        const auto frame = QByteArray::fromRawData(reinterpret_cast<const char*>(sending.constBits()),
                                                   sending.sizeInBytes());
        ensure(process.write(frame) == frame.size(), "Could not send a frame to the encoder.");
        QElapsedTimer timer;
        timer.start();
        while (process.bytesToWrite() > 0) {
            work.check();
            process.waitForBytesWritten(100);
            ensure(timer.elapsed() < 30000 && process.state() != QProcess::NotRunning,
                   "Video encoding stopped early.");
        }
    }
    void finish(const Work& work) {
        process.closeWriteChannel();
        QElapsedTimer timer;
        timer.start();
        while (process.state() != QProcess::NotRunning) {
            work.check();
            process.waitForFinished(100);
            ensure(timer.elapsed() < 90000, "Timed out finalizing the movie.");
        }
        ensure(process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
               "Video encoding failed.");
    }
    // Decoding up to a late first frame can take minutes. Every later frame should follow quickly.
    void read(QImage& image, const Work& work) {
        const int patience = std::exchange(started, true) ? 30000 : 30 * 60000;
        QElapsedTimer timer;
        timer.start();
        qsizetype at = 0;
        auto* dest = reinterpret_cast<char*>(image.bits());
        while (at < image.sizeInBytes()) {
            work.check();
            if (!process.bytesAvailable())
                process.waitForReadyRead(80);
            auto n = process.read(dest + at, image.sizeInBytes() - at);
            ensure(n >= 0 && (n > 0 || process.state() != QProcess::NotRunning) &&
                       timer.elapsed() < patience,
                   "A source ended before the requested frame.");
            at += n;
        }
    }

  private:
    QImage sending;
    QProcess process;
    bool started = false;
};
double startSeconds(const QJsonObject& metadata, int index) {
    for (const auto& entry : metadata["streams"].toArray())
        if (const auto stream = entry.toObject(); stream["index"].toInt(-1) == index)
            return stream["start_time"].toString().toDouble();
    return 0;
}

struct Reader {
    Id source;
    int position = -1;
    QImage frame;
    std::unique_ptr<Pipe> decoder;
    bool jumped = false;
    void start(const QString& path, int first, const MediaFile& file, const Work& work, bool jump) {
        const auto metadata = probe(path, false, work);
        auto info = parseInfo(metadata, &file);
        ensure(info.width == file.width && info.height == file.height && info.rate == file.source.rate &&
                   info.frames == file.source.frames,
               "A source no longer matches the saved format.");
        const auto w = info.width + info.width % 2, h = info.height + info.height % 2;
        // Steady footage can start near a late frame. The decoder begins a second early, at a
        // keyframe, and the clock below makes the wanted frame number zero. Uneven footage has to
        // be counted from its beginning.
        const auto& rate = info.rate;
        const double origin = startSeconds(metadata, info.videoIndex), late = first / rate.fps();
        jumped = jump && !info.variable && late > 2;
        auto options =
            videoArgs(info, jumped ? Span{0, info.frames - first} : Span{first, info.frames}, false);
        auto filterIndex = options.indexOf("-vf") + 1;
        QStringList seek;
        if (jumped) {
            seek = {"-copyts", "-seek_timestamp",
                    "1",       "-noaccurate_seek",
                    "-ss",     QString::number(origin + late - 1, 'f', 6)};
            const auto clock = QString("setpts=PTS-(%1+%2*%3/%4)/TB")
                                   .arg(info.videoStart)
                                   .arg(first)
                                   .arg(rate.denominator())
                                   .arg(rate.numerator());
            options[filterIndex].replace(0, QString("setpts=PTS-STARTPTS").size(), clock);
        }
        options[filterIndex] =
            options[filterIndex].left(options[filterIndex].lastIndexOf(",scale=")) +
            QString(",scale=%1:%2:in_color_matrix=%3:in_range=%4:out_range=full,format=bgra")
                .arg(w)
                .arg(h)
                .arg(info.inputMatrix, info.fullRange || !info.transfer.isEmpty() ? "full" : "limited");
        options << "-an" << "-threads:v" << "1" << "-f" << "rawvideo" << "pipe:1";
        decoder = std::make_unique<Pipe>(seek + inputArgs(path) + options);
        source = file.source.id;
        position = first - 1;
        frame = QImage(w, h, QImage::Format_RGB32);
        ensure(!frame.isNull(), "Not enough memory to decode this frame.");
    }
    bool follows(const Id& id, int request) const {
        return decoder && source == id && request >= position && request - position <= 96;
    }
    QImage next(const QString& path, const MediaFile& file, int request, const Work& work) {
        if (!follows(file.source.id, request))
            start(path, request, file, work, true);
        try {
            advance(request, work);
        } catch (const std::runtime_error&) {
            work.check();
            if (!jumped)
                throw;
            // Some files cannot be entered in the middle. Decode them from the beginning.
            start(path, request, file, work, false);
            advance(request, work);
        }
        return frame;
    }
    void advance(int request, const Work& work) {
        for (; position < request; ++position)
            decoder->read(frame, work);
    }
};
// A dissolve plays two pictures on one lane. Two decoders let both run forward at once.
class LaneReader {
  public:
    QImage next(const QString& path, const MediaFile& file, int request, const Work& work) {
        size_t pick = 1 - recent;
        for (size_t i : {recent, 1 - recent})
            if (readers[i].follows(file.source.id, request)) {
                pick = i;
                break;
            }
        recent = pick;
        return readers[pick].next(path, file, request, work);
    }

  private:
    std::array<Reader, 2> readers;
    size_t recent = 0;
};
QStringList mixedAudio(const Sequence& seq, const Library& files, const std::map<Id, QString>& paths,
                       const QTemporaryDir& scratch, const Work& work) {
    if (!seq.hasAudio())
        return {};
    std::map<Id, QByteArray> sources;
    std::vector<std::unique_ptr<QFile>> inputs;
    for (const auto& c : seq.clips)
        if (c.sound && seq.audible(c.sound->lane)) {
            const auto& sid = c.audioSource().id;
            if (sources.contains(sid))
                continue;
            const auto& path = paths.at(sid);
            auto info = parseInfo(probe(path, false, work), &files.at(sid));
            const auto samples = info.rate.sampleAt(info.frames);
            ensure(info.hasAudio, "Missing audio for a clip in this mix.");
            QString raw = scratch.filePath(QString("input%1.pcm").arg(sources.size()));
            auto options = audioArgs(info, 0, samples);
            options << "-vn" << "-f" << "s16le" << raw;
            transcode(path, options, samples, Work{work.cancelled, {}});
            auto pcm = std::make_unique<QFile>(raw);
            ensure(pcm->open(QIODevice::ReadOnly) && pcm->size() == samples * 4,
                   "Original sound is incomplete.");
            auto data = pcm->map(0, pcm->size());
            ensure(data, "Cannot map original sound.");
            sources.emplace(sid,
                            QByteArray::fromRawData(reinterpret_cast<const char*>(data), pcm->size()));
            inputs.push_back(std::move(pcm));
        }
    const auto path = scratch.filePath("mix.pcm");
    QFile audio(path);
    ensure(audio.open(QIODevice::WriteOnly), "Cannot stage the mix.");
    streamMix(seq, [&](const Id& id) { return sources.at(id); }, work, audio);
    ensure(audio.flush(), "Could not stage the sound mix. Check free disk space.");
    return {"-f", "s16le", "-ar", "48000", "-ac", "2", "-i", path};
}
} // namespace
void renderComposite(const Timeline& timeline, const QString& destination, QStringList output,
                     const std::map<Id, QString>& paths, const Work& work) {
    const auto& seq = timeline.sequence;
    auto canvas = timeline.canvas();
    Compositor graph(seq, canvas, timeline.speech);
    std::array<LaneReader, videoTracks> readers;
    QTemporaryDir scratch(QFileInfo(destination).absolutePath() + "/mix-XXXXXX");
    ensure(scratch.isValid(), "Cannot create temporary audio storage.");
    auto rate = seq.rate;
    QStringList args{"-n",
                     "-f",
                     "rawvideo",
                     "-pix_fmt",
                     "bgra",
                     "-s",
                     QString("%1x%2").arg(canvas.width()).arg(canvas.height()),
                     "-framerate",
                     QString("%1/%2").arg(rate.numerator()).arg(rate.denominator()),
                     "-i",
                     "pipe:0"};
    args += mixedAudio(seq, timeline.files, paths, scratch, work);
    args << "-vf"
         << "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,setparams=color_primaries=bt709:"
            "color_trc=bt709:colorspace=bt709:range=tv";
    Pipe encoder(args + output);
    int last = -1;
    const auto frames = seq.length();
    for (int i = 0; i < frames; ++i) {
        work.check();
        const auto picture = graph.frame(i, [&](const Clip& clip, int frame) {
            const auto& id = clip.source.id;
            return readers[clip.picture->lane].next(paths.at(id), timeline.files.at(id), frame, work);
        });
        encoder.write(picture, work);
        int percent = 99 * (i + 1) / frames;
        if (percent != last && work.progress)
            work.progress(percent);
        last = percent;
    }
    encoder.finish(work);
}
} // namespace aureon::media

#include "Cache.hpp"
#include "Codec.hpp"
#include "StripCache.hpp"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>

namespace aureon::media {
namespace {
constexpr qint64 maxVideoBytes = 8LL << 30;
constexpr qint64 maxJpegBytes = 16 * 1024 * 1024;
constexpr int stereoBytes = 4;
constexpr int maxPeaks = 8192;
constexpr int maxThumbs = 32;
const QString movie = "/pictures.mjpg";
const QString sound = "/sound.s16";
const QString indexFile = "/seek.idx";

void indexImages(const QString& folder, int count, const Work& work) {
    QFile pictures(folder + movie);
    QFile index(folder + indexFile);
    ensure(pictures.open(QIODevice::ReadOnly) && index.open(QIODevice::WriteOnly),
           "Cannot prepare the frame index.");
    QDataStream stream(&index);
    stream << qint64(0);
    // This is our own concatenated MJPEG stream with no external metadata. FF D9 ends each JPEG.
    qint64 consumed = 0;
    int frames = 0;
    QByteArray buffer;
    const QByteArray end("\xff\xd9", 2);
    while (!pictures.atEnd()) {
        work.check();
        const auto bytes = pictures.read(1024 * 1024);
        ensure(!bytes.isEmpty(), "Cannot read the preview cache.");
        buffer += bytes;
        qsizetype start = 0;
        for (;;) {
            const auto marker = buffer.indexOf(end, start);
            if (marker < 0)
                break;
            ensure(buffer.mid(start, 2) == QByteArray("\xff\xd8", 2), "Incomplete preview frame.");
            start = marker + 2;
            stream << qint64(consumed + start);
            ++frames;
        }
        consumed += start;
        buffer.remove(0, start);
        ensure(buffer.size() <= maxJpegBytes, "Preview frame exceeds the cache limit.");
    }
    ensure(
        frames == count && buffer.isEmpty() && stream.status() == QDataStream::Ok,
        "The preview frame count did not match the source. Try a shorter clip or a constant-rate copy.");
}

// Encode bounded chunks into a private staging file. Only publish after indexing
// the complete stream. Uneven timestamps always use the same absolute frame grid.
void chunkVideo(const QString& stage, const QString& path, const Info& info, const Work& work) {
    QFile joined(stage + movie);
    ensure(joined.open(QIODevice::WriteOnly), "Cannot stage the long preview.");
    const int chunk = qRound(120 * info.rate.fps());
    for (int first = 0; first < info.frames; first += chunk) {
        work.check();
        checkSpace(stage, 32LL << 20);
        const int last = std::min(first + chunk, info.frames);
        const double seek = info.variable ? 0 : first / info.rate.fps();
        auto options = videoArgs(info, info.variable ? Span{first, last} : Span{0, last - first}, true);
        const auto name = stage + "/chunk.mjpg";
        options << "-an" << "-c:v" << "mjpeg" << "-threads:v" << "3" << "-q:v" << "6"
                << "-fs" << QString::number(std::max<qint64>(1, maxVideoBytes - joined.size())) << "-f"
                << "mjpeg" << name;
        transcode(path, options, info.rate.sampleAt(last - first), {work.cancelled, {}}, seek);
        QFile part(name);
        ensure(part.open(QIODevice::ReadOnly) && part.size() + joined.size() <= maxVideoBytes,
               "Preview exceeds 8 GiB. Split this source.");
        while (!part.atEnd()) {
            work.check();
            auto bytes = part.read(1024 * 1024);
            ensure(!bytes.isEmpty() && joined.write(bytes) == bytes.size(),
                   "Cannot write a preview chunk.");
        }
        ensure(part.remove(), "Cannot finish a preview chunk.");
        if (work.progress)
            work.progress(last * 85 / info.frames);
    }
    ensure(joined.flush(), "Cannot finish the preview.");
}
void generate(const QString& cache, const QString& output, const QString& path, const Info& info,
              const Work& work) {
    const auto samples = info.rate.sampleAt(info.frames);
    const auto audioBytes = info.hasAudio ? samples * stereoBytes : 0;
    const bool chunks = !info.audioOnly && samples > 120LL * sampleRate;
    checkSpace(cache, (info.audioOnly ? 0
                                      : qMin<qint64>(chunks ? 512LL << 20 : 1536LL << 20,
                                                     qint64(info.frames) * 125000)) +
                          audioBytes);
    QTemporaryDir stage(cache + "/.proxy-XXXXXX");
    ensure(stage.isValid(), "Cannot create a local preview cache.");
    QStringList outputs;
    if (chunks)
        chunkVideo(stage.path(), path, info, work);
    else if (!info.audioOnly) {
        outputs = videoArgs(info, {0, info.frames}, true);
        outputs << "-an" << "-c:v" << "mjpeg" << "-threads:v" << "3" << "-q:v" << "3" << "-fs"
                << QString::number(maxVideoBytes) << "-f" << "mjpeg" << stage.path() + movie;
    }
    if (info.hasAudio) {
        outputs += audioArgs(info, 0, samples);
        outputs << "-vn" << "-f" << "s16le" << stage.path() + sound;
    }
    if (!outputs.empty())
        transcode(path, outputs, samples, chunks ? Work{work.cancelled, {}} : work);
    ensure(!info.hasAudio || QFileInfo(stage.path() + sound).size() == audioBytes,
           "Unable to prepare the expected audio samples.");
    if (!info.audioOnly)
        indexImages(stage.path(), info.frames, work);
    work.check();
    if (QDir().rename(stage.path(), output))
        stage.setAutoRemove(false);
    else
        ensure(QFileInfo(output).isDir(), "Cannot save the preview cache.");
}

void readIndex(Preview& preview, const QString& folder, int count) {
    QFile index(folder + indexFile);
    ensure(index.size() == (count + 1LL) * 8 && index.open(QIODevice::ReadOnly),
           "Invalid preview index.");
    QDataStream stream(&index);
    preview.offsets.reserve(count + 1);
    for (int i = 0; i <= count; ++i) {
        qint64 pos = -1;
        stream >> pos;
        ensure(pos >= 0 && pos <= maxVideoBytes + maxJpegBytes &&
                   (i == 0
                        ? pos == 0
                        : pos > preview.offsets.back() && pos - preview.offsets.back() <= maxJpegBytes),
               "Invalid preview frame offset.");
        preview.offsets.push_back(pos);
    }
    ensure(preview.offsets.last() == QFileInfo(preview.pictures).size(), "Incomplete preview cache.");
}

void loadSound(Preview& preview, const QString& path, Sample samples) {
    QFile file(path);
    ensure(file.open(QIODevice::ReadOnly) && file.size() == samples * stereoBytes,
           "Incomplete preview audio.");
    if (file.size() > 64 * 1024 * 1024) {
        auto disk = std::make_shared<QFile>(path);
        ensure(disk->open(QIODevice::ReadOnly) && disk->size() == file.size(),
               "Cannot open preview sound.");
        auto memory = disk->map(0, disk->size());
        ensure(memory, "Cannot map preview sound.");
        preview.audioFile = disk;
        preview.pcm = QByteArray::fromRawData(reinterpret_cast<const char*>(memory), file.size());
        return;
    }
    preview.pcm = file.read(samples * stereoBytes);
    ensure(preview.pcm.size() == samples * stereoBytes, "Cannot read preview audio.");
}
void findPeaks(Preview& preview, Sample samples) {
    if (!samples)
        return;
    const int bins = int(qMin<Sample>(maxPeaks, samples));
    preview.peaks.resize(bins);
    const auto* pcm = preview.pcm.constData();
    for (int bin = 0; bin < bins; ++bin) {
        int peak = 0;
        const auto end = (bin + 1) * samples / bins;
        for (auto n = bin * samples / bins; n < end; ++n) {
            const auto* frame = pcm + n * stereoBytes;
            peak = std::max({peak, std::abs(int(qFromLittleEndian<qint16>(frame))),
                             std::abs(int(qFromLittleEndian<qint16>(frame + 2)))});
        }
        preview.peaks[bin] = float(peak) / 32768.f;
    }
}
PreviewPtr load(const QString& folder, const Info& info, const Work& work) {
    auto preview = std::make_shared<Preview>();
    preview->lease = pinCache(folder);
    preview->pictures = folder + movie;
    if (!info.audioOnly) {
        readIndex(*preview, folder, info.frames);
        auto store = std::make_shared<FrameStore>();
        store->file.setFileName(preview->pictures);
        if (store->file.open(QIODevice::ReadOnly)) {
            const qint64 size = store->file.size();
            if (size > 0) {
                if (const uchar* mem = store->file.map(0, size)) {
                    store->mapped = mem;
                    store->mappedSize = size;
                    preview->store = std::move(store);
                }
            }
        }
    } else
        preview->virtualFrames = info.frames;
    const auto samples = info.hasAudio ? info.rate.sampleAt(info.frames) : 0;
    if (samples > 0)
        loadSound(*preview, folder + sound, samples);
    const auto tiles = info.audioOnly ? 0 : qMin(info.frames, maxThumbs);
    work.check();
    if (readStrips(folder, *preview, tiles, int(qMin<Sample>(maxPeaks, samples))))
        return preview;
    findPeaks(*preview, samples);
    for (int i = 0; i < tiles; ++i) {
        work.check();
        auto thumb = preview->frame(i * info.frames / tiles)
                         .scaled(224, 144, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        preview->thumbnails.append(thumb.convertToFormat(QImage::Format_RGB32));
    }
    work.check();
    writeStrips(folder, *preview);
    return preview;
}

} // namespace

void decodeSound(Preview& preview, const QString& path, Sample samples) {
    loadSound(preview, path, samples);
    findPeaks(preview, samples);
}
QImage Preview::frame(int sourceFrame) const {
    ensure(sourceFrame >= 0 && sourceFrame < frameCount(), "Requested frame lies outside the movie.");
    if (renderFrame)
        return renderFrame(sourceFrame);
    if (offsets.isEmpty())
        return {};
    const auto start = offsets[sourceFrame];
    const auto length = offsets[sourceFrame + 1] - start;
    QImage image;
    if (store && store->mapped && start >= 0 && length > 0 && start + length <= store->mappedSize) {
        image = QImage::fromData(store->mapped + start, int(length), "JPEG");
    } else {
        QFile file(pictures);
        ensure(file.open(QIODevice::ReadOnly) && file.seek(start),
               "Cannot read the preview. Reopen this project.");
        const auto jpg = file.read(length);
        image = QImage::fromData(jpg, "JPEG");
    }
    ensure(!image.isNull(), "Damaged preview frame. Reopen this project.");
    return image;
}

PreviewPtr preparePreview(const QString& cache, qint64 budget, const QString& path, const Info& info,
                          const MediaFile& file, const Work& work) {
    ensure(QDir().mkpath(cache), "The local preview folder is unavailable.");
    const auto folder = cache + "/v1-" + QString::fromStdString(file.digest);
    ensure(!QFileInfo(folder).isSymLink(), "Invalid local cache location.");
    PreviewPtr preview;
    if (QFileInfo(folder).isDir()) {
        try {
            preview = load(folder, info, work);
        } catch (const std::runtime_error&) {
            work.check();
            ensure(clearInactive(folder),
                   "A damaged preview is still open. Close other windows and retry.");
        }
    }
    if (!preview) {
        generate(cache, folder, path, info, work);
        preview = load(folder, info, work);
    }
    trimCache(cache, budget);
    return preview;
}
} // namespace aureon::media

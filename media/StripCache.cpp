#include "StripCache.hpp"
#include "Cache.hpp"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <cstring>

namespace aureon::media {
namespace {
constexpr auto indexVersion = quint32(0x41555201);
constexpr qint64 maxBytes = 5 * 1024 * 1024;
constexpr int hashSize = 32;
QByteArray checksum(QByteArrayView payload) {
    return QCryptographicHash::hash(payload, QCryptographicHash::Sha256);
}
bool validTile(int width, int height, int count) {
    if (count == 0)
        return width == 0 && height == 0;
    return width >= 1 && width <= 224 && height >= 1 && height <= 144 && count >= 1 && count <= 32;
}
constexpr int headerBytes = 6 * sizeof(quint32);
struct Strip {
    qint32 frames = 0, tiles = 0, peaks = 0, width = 0, height = 0;
    QByteArray payload;

    QImage image(int index) const {
        if (index < 0 || index >= tiles)
            return {};
        QImage frame(width, height, QImage::Format_RGB32);
        if (!frame.isNull()) {
            const auto start = headerBytes + 2 * peaks + index * frame.sizeInBytes();
            std::memcpy(frame.bits(), payload.constData() + start, frame.sizeInBytes());
        }
        return frame;
    }
};
bool readStrip(const QString& directory, Strip& strip) {
    QFile file(QDir(directory).filePath(stripFile));
    const QFileInfo info(file);
    if (info.isSymLink() || !info.isFile() || !file.open(QIODevice::ReadOnly) || file.size() > maxBytes)
        return false;
    auto data = file.read(maxBytes + 1);
    if (data.size() < headerBytes + hashSize || data.size() > maxBytes || !file.atEnd())
        return false;
    const auto stored = data.right(hashSize);
    data.chop(hashSize);
    if (checksum(data) != stored)
        return false;
    QDataStream input(data);
    quint32 version = 0;
    input >> version >> strip.frames >> strip.tiles >> strip.peaks >> strip.width >> strip.height;
    if (input.status() != QDataStream::Ok || version != indexVersion || strip.frames <= 0 ||
        !validTile(strip.width, strip.height, strip.tiles) || strip.peaks < 0 || strip.peaks > 8192)
        return false;
    if (data.size() != headerBytes + 2 * strip.peaks + 4 * strip.width * strip.height * strip.tiles)
        return false;
    strip.payload = std::move(data);
    return true;
}
} // namespace
QImage cachedTile(const QString& root, const QString& digest, int sourceFrame) {
    static const QRegularExpression key(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (sourceFrame < 0 || root.isEmpty() || !key.match(digest).hasMatch() ||
        QFileInfo(root).isSymLink())
        return {};
    const auto location = QDir(root).filePath("v1-" + digest);
#ifdef Q_OS_WIN
    // Windows may refuse to remove a file held open by the thumbnail worker.
    // Let cache cleanup finish before reading, or let it wait for this brief read.
    const auto guard = cacheMaintenance(root);
    if (!guard)
        return {};
#endif
    Strip strip;
    if (QFileInfo(location).isSymLink() || !readStrip(location, strip) || !strip.tiles ||
        sourceFrame >= strip.frames)
        return {};
    const auto nearest = (qint64(sourceFrame) * strip.tiles + strip.frames / 2) / strip.frames;
    return strip.image(std::min(strip.tiles - 1, int(nearest)));
}
bool readStrips(const QString& directory, Preview& preview, int tileCount, int peakCount) {
    Strip strip;
    if (!readStrip(directory, strip) || strip.frames != preview.frameCount() ||
        strip.tiles != tileCount || strip.peaks != peakCount)
        return false;
    QDataStream input(strip.payload);
    input.skipRawData(headerBytes);
    QVector<float> levels;
    QVector<QImage> images;
    for (int i = 0; i < strip.peaks; ++i) {
        quint16 level = 0;
        input >> level;
        if (level > 32768)
            return false;
        levels.append(float(level) / 32768.f);
    }
    if (input.status() != QDataStream::Ok)
        return false;
    for (int i = 0; i < strip.tiles; ++i) {
        auto frame = strip.image(i);
        if (frame.isNull())
            return false;
        images.append(std::move(frame));
    }
    preview.peaks = std::move(levels);
    preview.thumbnails = std::move(images);
    return true;
}
void writeStrips(const QString& directory, const Preview& preview) {
    const auto name = QDir(directory).filePath(stripFile);
    const auto size = preview.thumbnails.empty() ? QSize(0, 0) : preview.thumbnails.first().size();
    if (QFileInfo(name).isSymLink() ||
        !validTile(size.width(), size.height(), int(preview.thumbnails.size())) ||
        preview.peaks.size() > 8192)
        return;
    QByteArray data;
    QDataStream output(&data, QIODevice::WriteOnly);
    output << indexVersion << qint32(preview.frameCount()) << qint32(preview.thumbnails.size())
           << qint32(preview.peaks.size()) << qint32(size.width()) << qint32(size.height());
    for (float peak : preview.peaks)
        output << quint16(peak * 32768.f);
    for (const auto& tile : preview.thumbnails) {
        if (tile.size() != size || tile.format() != QImage::Format_RGB32)
            return;
        output.writeRawData(reinterpret_cast<const char*>(tile.constBits()), tile.sizeInBytes());
    }
    if (output.status() != QDataStream::Ok)
        return;
    data.append(checksum(data));
    QSaveFile file(name);
    // The decoded preview is still useful if storage is too tight for a derived index.
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size())
        file.commit();
}
} // namespace aureon::media

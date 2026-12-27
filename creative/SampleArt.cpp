#include "SampleArt.hpp"
#include <QCache>
#include <QPainter>
#include <algorithm>
#include <stdexcept>

namespace aureon::creative::sample {
QImage plate(const QString& name) {
    // Decoding is lazy, bounded and confined to the requesting render thread. QImage
    // shares its pixels until a caller draws on its own frame.
    thread_local QCache<QString, QImage> loaded(24 * 1024 * 1024);
    if (const auto* cached = loaded.object(name))
        return *cached;
    QImage frame(":/films/" + name + ".webp");
    if (frame.isNull())
        throw std::runtime_error(
            "A film sample could not open. Check the bundled images and WebP plugin.");
    if (frame.hasAlphaChannel())
        frame = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    loaded.insert(name, new QImage(frame), frame.sizeInBytes());
    return frame;
}

QImage camera(const QString& name, double zoom, QPointF anchor, QSize output) {
    const auto original = plate(name);
    const auto scale = std::clamp(zoom, 1., 2.);
    const QSizeF size = QSizeF(original.size()) / scale;
    const QRectF crop((original.width() - size.width()) * anchor.x(),
                      (original.height() - size.height()) * anchor.y(), size.width(), size.height());
    QImage out(output, QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(out.rect()), original, crop);
    p.end();
    return out;
}
} // namespace aureon::creative::sample

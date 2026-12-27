#include "Storyboard.hpp"
#include "SampleArt.hpp"
#include <QCryptographicHash>
#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace aureon::creative {
// A neutral title background leaves unwritten shots open to the editor.
QImage titleBackground(const QString& identity, int seed, double progress, QSize size) {
    const auto hash = QCryptographicHash::hash(identity.toUtf8() + QByteArray::number(seed),
                                               QCryptographicHash::Sha256);
    const auto key = static_cast<unsigned char>(hash.at(0));
    const auto phase = std::clamp(progress, 0., 1.);
    auto frame = sample::camera("story-light", 1.015 + .05 * phase, {.7, .3});
    if (frame.size() != size) {
        const auto scaled = frame.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        frame = scaled.copy((scaled.width() - size.width()) / 2,
                            (scaled.height() - size.height()) / 2, size.width(), size.height());
    }
    const double sx = size.width() / 1280.;
    const double sy = size.height() / 720.;
    const double sr = std::max(sx, sy);
    QPainter p(&frame);
    p.setRenderHint(QPainter::Antialiasing);
    const auto x = (817 + 255 * phase + 95 * std::sin(key)) * sx;
    QRadialGradient mist(x, (238 + 94 * std::cos(key + phase * 1.7)) * sy, 535 * sr);
    mist.setColorAt(0, QColor::fromHsl(150 + key % 90, 99, 140, 60));
    mist.setColorAt(1, Qt::transparent);
    p.fillRect(frame.rect(), mist);
    p.setPen(Qt::NoPen);
    QRandomGenerator random(key + 123);
    for (int i = 0; i < 74; ++i) {
        const double r = .27 + random.generateDouble() * 1.38;
        p.setBrush(QColor(246, 217, 183, random.bounded(34, 114)));
        p.drawEllipse(QPointF((random.bounded(1340) - phase * r * 40) * sx,
                              (random.bounded(720) - phase * r * 13) * sy),
                      r, r);
    }
    p.end();
    return frame;
}
} // namespace aureon::creative

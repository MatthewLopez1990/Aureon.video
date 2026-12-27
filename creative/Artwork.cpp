#include "Artwork.hpp"
#include "SampleArt.hpp"
#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace aureon::creative {
namespace {
// Cast the spray in three depth bands. Streak length follows exposure and speed.
void spray(QPainter& p, double seconds, int seed) {
    QRandomGenerator stream(928 + seed);
    for (int i = 0; i < 236; ++i) {
        const double depth = .45 + (i % 3) * .44;
        const double velocity = (90. + stream.bounded(185)) * depth;
        const double x = std::fmod(stream.bounded(1340) + seconds * velocity, 1340.) - 30;
        const double y = std::fmod(stream.bounded(780) + seconds * velocity * .62, 780.) - 30;
        const double glow = .5 + .5 * std::sin(2.1 * seconds + i);
        QColor color = x < 530 ? QColor("#ffdc9b") : QColor("#d5e2eb");
        color.setAlpha(int(16 + glow * stream.bounded(78)));
        p.setPen(QPen(color, depth, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x, y), QPointF(x + velocity / 80., y + velocity / 130.));
    }
}

void splinters(QPainter& p, double after) {
    if (after < 0 || after > .9)
        return;
    QRandomGenerator stream(296);
    for (int i = 0; i < 135; ++i) {
        const double vx = stream.bounded(1150) - 575.;
        const double vy = 130. + stream.bounded(460);
        const double y = 351. - after * vy + 820 * after * after;
        const double x = 781. + after * vx;
        const double radius = .5 + stream.generateDouble() * 2.5;
        if (y > 575.)
            continue;
        QColor gold(i % 3 ? "#ffe7b4" : "#f0a04f");
        gold.setAlphaF((.4 + .55 * std::cos(i) * std::cos(i)) * (1 - after));
        p.setPen(QPen(gold, radius, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x, y), QPointF(x + vx / 116., y + (1640 * after - vy) / 116.));
    }
}

// The mallet's striking surface is at (85%,89%) in its transparent source.
// Swing around an off-camera grip. Contact coincides with the first impact sample.
void hammer(QPainter& p, double seconds) {
    constexpr double pivotX = -238, contactY = 333, radius = 1021, width = 1204;
    const double after = seconds - 1.;
    const double lift = std::clamp(seconds / .61, 0., 1.);
    const double fall = std::clamp((seconds - .61) / .39, 0., 1.);
    const double backswing = 12. + 19. * (.5 - .5 * std::cos(std::numbers::pi * lift));
    const double bounce = std::min(1., std::max(0., after) * 2.9);
    const double arc = after < 0
                           ? backswing * (1 - fall * fall)
                           : 5.6 * std::sin(bounce * std::numbers::pi) + 4.8 * std::clamp(after, 0., 1.);
    p.save();
    p.translate(pivotX, contactY - 252);
    p.rotate(-arc);
    constexpr double h = width * (941. / 1672.);
    p.drawImage(QRectF(radius - width * .85, 252. - h * .89, width, h), sample::plate("rain-mallet"));
    p.restore();
    splinters(p, after);
}

QString characterView(const QString& view, bool winter) {
    const QString prefix = winter ? "fox-" : "noah-";
    if (view == "Back")
        return prefix + "back";
    if (view == "Profile")
        return prefix + "profile";
    return prefix + "front";
}

QString setting(const QString& view, bool winter) {
    if (view == "Lighting")
        return winter ? "snow-branch" : "rain-dusk";
    if (view == "Detail")
        return winter ? "snow-tracks" : "rain-impact";
    return winter ? "snow-wide" : "rain-deck";
}

QString reference(const QString& type, const QString& view, const QString& subject) {
    const bool fox = subject.contains("fox", Qt::CaseInsensitive);
    if (type == "Character")
        return characterView(view, fox);
    const bool winter = fox || subject.contains("snow", Qt::CaseInsensitive) ||
                        subject.contains("pine", Qt::CaseInsensitive) ||
                        subject.contains("winter", Qt::CaseInsensitive);
    if (type == "Prop")
        return winter || subject.contains("branch", Qt::CaseInsensitive) ? "snow-branch" : "rain-prop";
    if (type == "Set")
        return setting(view, winter);
    return winter ? "snow-tracks" : "rain-dusk";
}
} // namespace

QImage deck(Scene scene, double seconds, int variant) {
    const auto time = std::max(0., seconds);
    const bool wide = scene == Scene::Wide;
    const auto t = std::clamp(time / (wide ? 4. : 6.), 0., 1.);
    const auto extra = (variant % 5) * .012;
    auto frame = scene == Scene::Strike ? sample::camera("rain-impact")
                 : wide ? sample::camera("rain-wide", 1. + extra + t * .115, {.52, .70})
                        : sample::camera("rain-follow", 1.048 + extra + t * .072, {.12 + .81 * t, .04});
    QPainter p(&frame);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    if (scene == Scene::Strike)
        hammer(p, time);
    spray(p, time, variant);
    p.end();
    return frame;
}

QImage study(const QString& type, const QString& view, const QString& name, int version) {
    const auto key = reference(type, view, name);
    auto source = sample::plate(key);
    const auto framing = (version + 11) % 12;
    // A later sample view is a new framing. It never rewrites an earlier pin.
    double zoom = 1. + .06 * framing;
    if (type == "Prop" && view == "Detail")
        zoom += .86;
    if (type == "Character" && view == "Closeup")
        zoom *= name.contains("fox", Qt::CaseInsensitive) ? 1.9 : 3.;
    if (type == "Character" && view == "Wide") {
        const int edge = source.height() * 16 / 9;
        const int margin = (edge - source.width()) / 2;
        QImage frame(edge, source.height(), QImage::Format_RGB32);
        QPainter painter(&frame);
        painter.drawImage(QRect(0, 0, margin, frame.height()), source, QRect(0, 0, 1, source.height()));
        painter.drawImage(margin, 0, source);
        painter.drawImage(QRect(margin + source.width(), 0, margin + 1, frame.height()), source,
                          QRect(source.width() - 1, 0, 1, source.height()));
        painter.end();
        return frame.scaledToWidth(1280, Qt::SmoothTransformation);
    }
    const int side = int(std::min(source.width(), source.height()) / zoom);
    const double focus = key == "rain-dusk"   ? .12
                         : key == "rain-prop" ? .82
                         : key == "snow-wide" ? .05
                                              : .5;
    const double height = type == "Character" ? .06 : .50;
    auto crop = source.copy(int((source.width() - side) * focus), int((source.height() - side) * height),
                            side, side);
    return crop.scaled(720, 720, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_RGB32);
}
} // namespace aureon::creative

#include "MotionArt.hpp"
#include "MotionRecipe.hpp"
#include "media/Codec.hpp"
#include <QGuiApplication>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace aureon::creative {
namespace {
double smooth(double x) {
    x = std::clamp(x, 0., 1.);
    return x * x * (3. - 2. * x);
}
double travel(const QString& curve, double t) {
    if (curve == "hold")
        return .5;
    if (curve == "return")
        return .5 - .5 * std::cos(2 * std::numbers::pi * t);
    if (curve == "reverse")
        return 1. - smooth(t);
    return curve == "smooth" ? smooth(t) : t;
}
void plate(QPainter& p, QSize size, const QImage& photo, double phase, bool titled) {
    const double w = size.width(), h = size.height(), unit = std::min(w, h);
    const auto box = QSizeF(w * .78, h * (titled ? .54 : .78));
    const auto scaled = QSizeF(photo.size()).scaled(box, Qt::KeepAspectRatio);
    QRectF plane({}, scaled * (.92 + .08 * phase));
    plane.moveCenter({w * .5, h * (titled ? .34 : .5)});
    const double edge = unit * .012;
    p.setPen(Qt::NoPen);
    if (!photo.hasAlphaChannel()) {
        p.setBrush(QColor(0, 0, 0, 85));
        p.drawRoundedRect(plane.adjusted(-edge, 0, edge, edge * 2), edge, edge);
        p.setBrush(QColor(255, 255, 255, 155));
        const double line = std::max(1., unit * .002);
        p.drawRect(plane.adjusted(-line, -line, line, line));
    }
    p.drawImage(plane, photo);
}
// Fit the entire line. Long lines can break between letters when there is no space.
QFont fitted(QPainter& p, const QString& text, QRectF area, int pixels, QFont::Weight weight,
             int flags) {
    QFont font;
    font.setWeight(weight);
    int low = 1, high = std::max(1, pixels);
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        font.setPixelSize(middle);
        p.setFont(font);
        const auto bounds = p.boundingRect(area, flags, text);
        if (bounds.width() <= area.width() + 1 && bounds.height() <= area.height() + 1)
            low = middle;
        else
            high = middle - 1;
    }
    font.setPixelSize(low);
    return font;
}
void type(QPainter& p, QSize size, const MotionBeat& beat, double t) {
    const bool left = beat.layout != "center";
    const bool low = beat.layout == "lower" || beat.picture;
    const double w = size.width(), h = size.height(), unit = std::min(w, h);
    const double enter = smooth(t);
    const double y = h * (low ? .785 : .51) + (1. - enter) * unit * .032;
    const double x = w * .083;
    const double copyWidth = w - 2 * x;
    const int flags =
        (left ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter | Qt::TextWrapAnywhere;
    p.setOpacity(enter);
    QLinearGradient shade(0, y - h * .35, 0, y + h * .35);
    shade.setColorAt(0, Qt::transparent);
    shade.setColorAt(.5, QColor(2, 5, 12, 163));
    shade.setColorAt(1, low ? QColor(2, 5, 12, 116) : QColor(2, 5, 12, 0));
    p.fillRect(QRectF(0, 0, w, h), shade);
    const double center = y - (beat.detail.isEmpty() ? 0 : unit * .037);
    const double band = std::min(unit * .19, h * .165);
    const double line = unit * (.05 + .056 * enter);
    p.fillRect(QRectF(left ? x : (w - line) / 2, center - band * .68, line, std::max(1., unit * .006)),
               QColor(beat.accent));
    if (!beat.headline.isEmpty()) {
        const QRectF area(x, center - band / 2, copyWidth, band);
        p.setFont(
            fitted(p, beat.headline, area, qRound(unit * (low ? .073 : .100)), QFont::DemiBold, flags));
        p.setPen(Qt::white);
        p.drawText(area, flags, beat.headline);
    }
    if (!beat.detail.isEmpty()) {
        const QRectF area(x, beat.headline.isEmpty() ? center : center + band * .49, copyWidth,
                          unit * .083);
        p.setFont(fitted(p, beat.detail, area, qRound(unit * .035), QFont::Medium, flags));
        p.setPen(QColor("#f0ede8"));
        p.drawText(area, flags, beat.detail);
    }
}
QImage paintBeat(const MotionBeat& beat, const QList<QImage>& photos, double t, int seed, QSize size,
                 double titlePhase = 1.) {
    const double phase = travel(beat.curve, t);
    auto image = motionArt(beat.scene, QColor(beat.accent), QColor(beat.sky), phase, seed, size,
                           beat.energy / 100.);
    const bool titles = !beat.headline.isEmpty() || !beat.detail.isEmpty();
    if (!beat.picture && !titles)
        return image;
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform |
                     QPainter::TextAntialiasing);
    if (beat.picture) {
        media::ensure(beat.picture > 0 && beat.picture <= photos.size() &&
                          !photos.at(beat.picture - 1).isNull(),
                      "A motion picture is missing.");
        plate(p, size, photos.at(beat.picture - 1), phase, titles);
    }
    if (titles && qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        type(p, size, beat, titlePhase);
    p.end();
    return image;
}
QImage bridge(QImage before, const QImage& after, const QString& join, double t) {
    QPainter p(&before);
    if (join == "dip") {
        if (t >= .5)
            p.drawImage(0, 0, after);
        p.fillRect(before.rect(), QColor(0, 0, 0, qRound(255 * (1. - std::abs(2 * t - 1.)))));
    } else {
        if (join == "wipe")
            p.setClipRect(0, 0, qRound(t * before.width()), before.height());
        else
            p.setOpacity(t);
        p.drawImage(0, 0, after);
    }
    p.end();
    return before;
}
} // namespace
QImage motionFrame(const MotionRecipe& recipe, const QList<QImage>& pictures, int frame, int frames,
                   int seed, QSize size) {
    media::ensure(frame >= 0 && frame < frames, "Choose a frame inside the take.");
    const auto times = motionBoundaries(recipe, frames);
    const int index = int(std::upper_bound(times.begin(), times.end(), frame) - times.begin()) - 1;
    const int length = times[index + 1] - times[index], local = frame - times[index];
    const auto& beat = recipe[index];
    const double phase = length == 1 ? .5 : double(local) / (length - 1);
    // Cap a title entrance at half a second, even on a long hold.
    const double enter = length <= 2 ? 1. : double(local) / std::clamp(length / 6, 1, 12);
    auto drawn = paintBeat(beat, pictures, phase, seed, size, enter);
    const int overlap = std::min(10, length / 4);
    if (!index || beat.join == "cut" || local >= overlap)
        return drawn;
    auto prior = paintBeat(recipe[index - 1], pictures, 1., seed, size);
    return bridge(std::move(prior), drawn, beat.join, smooth(double(local + 1) / (overlap + 1)));
}
} // namespace aureon::creative

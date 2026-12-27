#include "SampleArt.hpp"
#include "Storyboard.hpp"
#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace aureon::creative {
namespace {
void powder(QPainter& p, QPointF center, double radius, int opacity) {
    p.setPen(Qt::NoPen);
    if (radius < 2.) {
        p.setBrush(QColor(235, 245, 255, opacity));
    } else {
        QRadialGradient light(center, radius);
        light.setColorAt(0, QColor(255, 254, 251, opacity));
        light.setColorAt(.44, QColor(223, 236, 255, opacity * 2 / 3));
        light.setColorAt(1, QColor(231, 240, 255, 0));
        p.setBrush(light);
    }
    p.drawEllipse(center, radius, radius);
}

void snowfall(QPainter& p, double time) {
    QRandomGenerator seed(5157);
    for (int i = 0; i < 460; ++i) {
        const double scale = .48 + seed.generateDouble() * 1.30;
        const double radius = (i % 13 == 0) ? 3.8 * scale : .85 * scale;
        const double wind = 34 * std::sin(i + .67 * time) - 36 * time;
        const double x = std::fmod(2750 + seed.bounded(1375) + wind * scale, 1375.) - 45;
        const double y =
            std::fmod(seed.bounded(770) + (49 + seed.bounded(67)) * time * scale, 770.) - 25;
        powder(p, {x, y}, radius, seed.bounded(43, 141));
    }
}

void flurry(QPainter& p, double time) {
    QRandomGenerator seed(636);
    for (int n = 0; n < 470; ++n) {
        const double t = time - 1.2 - seed.generateDouble() * .85;
        const double x = 870. + seed.bounded(387) - (65 + seed.bounded(173)) * t;
        const double y = 65. + seed.bounded(115) + 190. * t * t;
        const double radius = seed.generateDouble() * 3.7 + .35;
        if (t > 0 && y < 750)
            powder(p, {x, y}, radius, 142);
    }
}
} // namespace

QImage winterScene(int angle, double progress) {
    const auto t = std::clamp(progress, 0., 1.);
    const auto duration = angle == 0 ? 4. : angle == 1 ? 5. : 3.;
    const auto start = angle == 0 ? 0. : angle == 1 ? 4. : 9.;
    auto frame = angle == 0   ? sample::camera("snow-wide", 1.07 - .065 * t, {.30, .54})
                 : angle == 1 ? sample::camera("snow-close", 1.01 + .033 * t, {.57, .02})
                              : sample::camera("snow-tracks", 1.13 - .12 * t, {.22, .8});
    QPainter p(&frame);
    p.setRenderHint(QPainter::Antialiasing);
    snowfall(p, start + t * duration);
    if (angle == 1)
        flurry(p, t * duration);
    p.end();
    return frame;
}
} // namespace aureon::creative

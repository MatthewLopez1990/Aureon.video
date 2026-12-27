#pragma once
#include <QImage>

namespace aureon::creative::sample {
QImage plate(const QString& name);
// Zoom is optical magnification. The anchor is a fraction of the original frame.
QImage camera(const QString& name, double zoom = 1., QPointF anchor = {.5, .5},
              QSize output = {1280, 720});
} // namespace aureon::creative::sample

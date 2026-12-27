#pragma once
#include <QColor>
#include <QImage>
#include <QStringList>

namespace aureon::creative {
// Stable scene keys, in the order the picker shows them.
QStringList motionScenes();

// One frame of a procedural scene. The picture depends only on the arguments, so frames can be
// rendered in any order and from any thread. Accent colors the light, sky colors the air.
// Progress is clamped to [0, 1] and energy to [0, 2]. The result is an opaque RGB32 image.
// Throws std::invalid_argument for an unknown scene or an unusable size.
QImage motionArt(const QString& scene, const QColor& accent, const QColor& sky, double progress,
                 int seed, QSize size, double energy = 1.);
} // namespace aureon::creative

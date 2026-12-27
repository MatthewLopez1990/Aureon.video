#pragma once
#include "core/edit/Sequence.hpp"
#include <QJsonObject>

namespace aureon::creative {
// How a take goes into the cut: the part to use, its speed, framing, color and volume. The footage
// itself never changes, so every setting can be taken back.
struct Shape {
    Span part = {}; // Source frames. Empty keeps the whole take.
    int speed = 100;
    double x = .5, y = .5, scale = 1;
    double exposure = 0, contrast = 1, warmth = 0, saturation = 1, midtones = 0;
    Tones tones = {};
    double gain = 1;
    // The filmmaker chose how long this take runs, so nothing else shortens it.
    bool timed() const { return part != Span{} || speed != 100; }
    bool operator==(const Shape&) const = default;
};
// Throws when the shape does not fit the footage.
Clip shapedClip(Id id, const Source& source, const Shape& shape, Rate project, int at = 0,
                int videoLane = 0, int audioLane = 0);
void validateShape(const Shape& shape, const Source& source);
QJsonObject encodeShape(const Shape& shape);
Shape parseShape(const QJsonObject& data);
} // namespace aureon::creative

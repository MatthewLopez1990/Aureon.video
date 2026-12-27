#include "Shape.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace aureon::creative {
namespace {
// Every number of a shape, under the name it has in projects and in the editor.
template <class S> auto numbers(S& shape) {
    using Value = std::conditional_t<std::is_const_v<S>, const double, double>;
    return std::vector<std::pair<const char*, Value*>>{
        {"x", &shape.x},
        {"y", &shape.y},
        {"scale", &shape.scale},
        {"exposure", &shape.exposure},
        {"contrast", &shape.contrast},
        {"warmth", &shape.warmth},
        {"saturation", &shape.saturation},
        {"midtones", &shape.midtones},
        {"shadows", &shape.tones.shadows},
        {"highlights", &shape.tones.highlights},
        {"tint", &shape.tones.tint},
        {"blacks", &shape.tones.blacks},
        {"whites", &shape.tones.whites},
        {"gain", &shape.gain}};
}
// The first frame of the retimed clip that shows this source frame.
int retimed(int frame, const Source& source, Rate project, int speed) {
    const auto top = Sample(frame) * source.rate.denominator() * project.numerator() * 100;
    const auto bottom = Sample(source.rate.numerator()) * project.denominator() * speed;
    return int(std::min<Sample>(maxFrames, (top + bottom - 1) / bottom));
}
} // namespace
Clip shapedClip(Id id, const Source& source, const Shape& shape, Rate project, int at, int videoLane,
                int audioLane) {
    validateShape(shape, source);
    auto clip = clipFrom(std::move(id), source, {}, at, videoLane, audioLane);
    clip.speed = shape.speed;
    const int available = clip.available(project);
    Span range{0, available};
    if (shape.part != Span{}) {
        range.first = std::min(retimed(shape.part.first, source, project, shape.speed), available - 1);
        if (shape.part.end < source.frames)
            range.end = std::clamp(retimed(shape.part.end, source, project, shape.speed),
                                   range.first + 1, available);
    }
    if (clip.picture)
        clip.picture->range = range;
    if (clip.sound)
        clip.sound->range = range;
    clip.look = {.exposure = shape.exposure,
                 .contrast = shape.contrast,
                 .warmth = shape.warmth,
                 .saturation = shape.saturation,
                 .midtones = shape.midtones,
                 .motion = {},
                 .tones = shape.tones};
    if (const Motion place{0, shape.x, shape.y, shape.scale}; place != Motion{})
        clip.look.motion = {place};
    clip.mix.gain = shape.gain;
    return clip;
}
void validateShape(const Shape& shape, const Source& source) {
    const auto within = [](double value, double low, double high) { return value >= low && value <= high; };
    if (shape.part != Span{} &&
        (shape.part.first < 0 || shape.part.end > source.frames || shape.part.size() < 1))
        throw std::invalid_argument("Keep at least one frame of the take.");
    if (shape.speed < minSpeed || shape.speed > maxSpeed)
        throw std::invalid_argument("Choose a speed from 25% to 400%.");
    if (!within(shape.x, -1, 2) || !within(shape.y, -1, 2) || !within(shape.scale, 1, 5))
        throw std::invalid_argument("Choose a zoom from 100% to 500%.");
    const auto& tones = shape.tones;
    bool good = within(shape.exposure, -4, 4) && within(shape.contrast, 0, 3) &&
                within(shape.saturation, 0, 3) && within(shape.gain, 0, 4);
    for (double value : {shape.warmth, shape.midtones, tones.shadows, tones.highlights, tones.tint,
                         tones.blacks, tones.whites})
        good &= within(value, -1, 1);
    if (!good)
        throw std::invalid_argument("Check the color and volume of this take.");
}
QJsonObject encodeShape(const Shape& shape) {
    QJsonObject data{{"first", shape.part.first}, {"end", shape.part.end}, {"speed", shape.speed}};
    for (const auto& [name, value] : numbers(shape))
        data.insert(QLatin1String(name), *value);
    return data;
}
Shape parseShape(const QJsonObject& data) {
    Shape shape;
    shape.part = {data["first"].toInt(), data["end"].toInt()};
    shape.speed = data["speed"].toInt(100);
    for (const auto& [name, value] : numbers(shape))
        *value = data[QLatin1String(name)].toDouble(*value);
    return shape;
}
} // namespace aureon::creative

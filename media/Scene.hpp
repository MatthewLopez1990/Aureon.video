#pragma once
#include "core/edit/Sequence.hpp"
#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QStringList>
#include <memory>

class QPainter;
// An animated graphic: shapes, type and pictures that enter, move and leave on their own clocks.
// Positions are parts of the frame. Text, circles and line widths are parts of its shorter side, so one
// graphic works in a wide film and on a phone. Colors are "#rrggbb", "#aarrggbb" or a palette entry "@1".
namespace aureon::media {
struct Moves {
    QString style = "none";
    QString by = "all";  // all, line, word or letter
    double at = 0;       // Seconds from the start. For an exit: seconds left after it.
    double length = .6;  // Of one part.
    double stagger = .04; // Between parts.
    QString ease = "expo";
    bool operator==(const Moves&) const = default;
};
struct Loop {
    QString style = "none";
    double amount = .5, period = 2;
    bool operator==(const Loop&) const = default;
};
struct Keyframe {
    QString prop;
    double at = 0; // Seconds from the start. Below zero counts back from the end.
    double value = 0;
    QString ease = "inout"; // How the value arrives here.
    bool operator==(const Keyframe&) const = default;
};
struct Element {
    QString id, name;
    QString shape = "text";
    double x = .5, y = .5, w = 0, h = 0, angle = 0, opacity = 1;
    QString align = "center"; // Which edge x stands for: left, center or right.
    // Type. "{n}" in the text counts from one number to another.
    QString text, font = "sans";
    double size = .08, tracking = 0, leading = 1.12;
    int weight = 700;
    bool caps = false, italic = false;
    double from = 0, to = 100, counting = 1.2;
    int decimals = 0;
    // Paint
    QString fill = "@1", fill2, stroke, box;
    double slant = 90, line = 0, radius = 0, pad = .25;
    double shadow = 0, glow = 0, glass = 0, soft = 0, value = 1;
    QString blend = "normal", mask;
    QString path;          // Points from 0 to 1 inside w and h: M L H V C Q Z.
    QString kind = "dust"; // Particles.
    int amount = 60;
    QByteArray picture; // PNG or JPEG
    Moves in, out{.length = .35};
    Loop loop;
    QList<Keyframe> keys;
    bool operator==(const Element&) const = default;
};
struct Scene {
    QString name;
    QStringList palette;
    QList<Element> elements;
    bool operator==(const Scene&) const = default;
};
QStringList sceneShapes(), sceneMoves(), sceneLoops(), sceneEases(), sceneFonts(), sceneBlends(),
    sceneParticles(), sceneKeys();
// Unknown words and impossible numbers become the nearest thing that can be drawn. Something that is
// not a graphic at all is refused.
Scene readScene(const QByteArray& json);
QByteArray writeScene(const Scene&);
// Every setting of an element by name, for an editor.
QJsonObject describeElement(const Element&);
QColor sceneInk(const Scene&, const QString&);
// The shortest time that shows every entrance and exit. A shorter graphic plays them faster.
double sceneLength(const Scene&);
void paintScene(QPainter&, QSizeF, const Scene&, double seconds, double length);
// The parts of the frame an element, or everything, covers when it stands still.
QRectF elementBounds(const Scene&, const Element&, QSizeF);
QRectF sceneBounds(const Scene&, QSizeF);
// The scene inside a graphic. Recent ones are remembered.
std::shared_ptr<const Scene> sceneOf(const std::string& content);
} // namespace aureon::media

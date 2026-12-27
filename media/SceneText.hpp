#pragma once
#include "Scene.hpp"
#include <QGlyphRun>
#include <QPainterPath>

// Type as outlines, cut into the pieces that can move on their own.
namespace aureon::media {
struct Glyphs {
    QPainterPath path;
    QList<QGlyphRun> drawn; // Color glyphs, such as emoji, have no outline.
    QRectF cell;            // The full height of the line, so pieces of one line move together.
    int line = 0, word = 0;
};
struct Typeset {
    QList<Glyphs> letters;
    QRectF bounds;
    double pixels = 0; // After fitting it into its box.
};
// Around the element's own point: x follows its alignment and y is the middle.
Typeset typeset(const Element&, const QString& text, QSizeF canvas);
QList<Glyphs> pieces(const Typeset&, const QString& by);
int pieceCount(const QString& text, const QString& by);
} // namespace aureon::media

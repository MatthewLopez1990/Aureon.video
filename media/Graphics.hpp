#pragma once
#include "core/edit/Speech.hpp"
#include <QPainter>
#include <QUrl>

namespace aureon::media {
std::string readLogo(const QUrl&);
void drawGraphic(QPainter&, QSize, const Graphic&, int offset, int length);
void drawLayer(QPainter&, QSize, const GraphicLayer&, int position, double fps);
void drawCaption(QPainter&, QSize, const Cue&, int position, const Captions&);
} // namespace aureon::media

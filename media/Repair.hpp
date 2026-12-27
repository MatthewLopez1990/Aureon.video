#pragma once
#include "Engine.hpp"
#include "Seam.hpp"
#include <QRectF>

// Fix part of a shot without changing its length. Every span counts frames of the source file.
namespace aureon::media {
// Small frames from an open preview, for a scan that needs no decoding of the original.
Strip previewStrip(const Preview& preview, Span frames, const Work& work = {});

// Where the subject moves, as a share of the picture, with some room around it. Each moment is a few
// neighboring frames, so falling snow and grain cancel out. A camera move gives the whole picture.
QRectF movingArea(const QList<Strip>& moments);

// Take the bad frames out and let the good ones around them carry the motion across the gap.
// Writes only `written`, so frame n of the new file is frame written.first + n of the source.
void repairMotion(const QString& sourcePath, const MediaFile& file, Span clip, Span written,
                  const QList<Glitch>& glitches, const QString& destination, const Work& work = {});

// Lay an edited version of `edited` over the source. Edges inside the clip blend over a few frames.
void applyEditedFootage(const QString& sourcePath, const MediaFile& file, Span clip, Span written,
                        Span edited, const QString& takePath, const QString& destination,
                        const Work& work = {});

// A silent H.264 copy of a few seconds, ready to send to an editing model.
void writeExcerpt(const QString& sourcePath, const MediaFile& file, Span frames, int shortSide,
                  const QString& destination, const Work& work = {});
} // namespace aureon::media

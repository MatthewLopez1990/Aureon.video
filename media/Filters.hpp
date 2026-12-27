#pragma once
#include "Engine.hpp"
#include "Seam.hpp"
#include <QStringList>

// Shared by the operations that write a new source file from existing footage.
namespace aureon::media {
void runFfmpeg(const QStringList& args, const Work& work, const QString& error);
// Bring footage to full range BGRA at a given size and its own steady frame rate.
QString normVideoFilter(const Info& info, int width, int height);
// Tag and convert finished frames as standard Rec. 709 video.
QString colorTags();
QString finishFilter(const Rate& rate);
QStringList finishArgs(int frames);
// High quality settings for a piece that is decoded again before the final file.
QStringList draftArgs();
Strip readStrip(const QString& path, const Info& info, Span frames, const Work& work);
} // namespace aureon::media

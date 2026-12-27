#pragma once
#include "Engine.hpp"

namespace aureon::media {
// A local, disposable index of the display assets for one immutable source.
inline constexpr auto stripFile = "strips-v1.bin";
// Browsing is read-only. Never start a decoder or open a project to draw the picker.
QImage cachedTile(const QString& root, const QString& digest, int sourceFrame);
bool readStrips(const QString& directory, Preview& preview, int tileCount, int peakCount);
void writeStrips(const QString& directory, const Preview& preview);
} // namespace aureon::media

#pragma once
#include "Engine.hpp"

namespace aureon::media {
enum class LocalVideoExtend { Flow, Hold };

// Extend a video source file locally at its tail (atStart=false) or head (atStart=true),
// preserving frames [0, clipEnd) for tail or [clipFirst, source.frames) for head untouched.
void extendVideoLocally(const QString& sourcePath, const MediaFile& file, int clipFirst, int clipEnd,
                        int extraFrames, bool atStart, LocalVideoExtend mode, bool extendSound,
                        const QString& destination, const Work& work = {});

// Stitch a generated continuation video (and optional audio) onto the tail or head of a source
// file. When atStart=true, continuation frames are reversed so outward motion leads into clipFirst.
// Frames that replay the original are skipped, and the take's color is matched at the join. Returns
// the frames added, which is fewer than wanted when the take is short.
int stitchVideoExtension(const QString& origPath, const MediaFile& origFile, int clipFirst,
                         int clipEnd, const QString& takePath, int wantedFrames, bool atStart,
                         bool includeAudio, const QString& destination, const Work& work = {});
} // namespace aureon::media

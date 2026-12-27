#pragma once
#include "Engine.hpp"
#include <vector>

namespace aureon::media {
// Where a soundtrack can carry a cut. Positions are timeline frames whose start is nearest the sound.
struct Rhythm {
    double bpm = 0, confidence = 0;  // Both stay zero when no steady beat is found.
    std::vector<int> beats, accents; // Sorted and unique. Accents need no steady beat.
};
// Reads the program mix: 48 kHz stereo s16le whose first sample is timeline frame zero.
// Up to eight seconds of sound around the range is heard for context but never reported.
Rhythm analyzeRhythm(const QByteArray& pcm, Rate rate, int startFrame, int endFrame, const Work& work);
} // namespace aureon::media

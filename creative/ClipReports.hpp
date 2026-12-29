#pragma once
#include "core/edit/Speech.hpp"
#include "media/Composition.hpp"

namespace aureon::creative {
struct ClipAudioReport {
    int clip = 0; // 1-based numberedClips index
    Id id;
    double lufs = -96.0;
    double minWindowDb = -96.0;
    double maxWindowDb = -96.0;
    double dropOffDb = 0.0;
    double startDb = -96.0;
    double endDb = -96.0;
    bool hasDropOff = false;
    bool harshStart = false;
    bool harshEnd = false;
};
struct ClipVisualReport {
    int clip = 0; // 1-based numberedClips index
    Id id;
    double luma = 0.0;
    double warmth = 0.0;
    double chroma = 0.0;
};
// The part of a clip that shows more than black or white. Empty when none of it does.
Span usableIn(const Clip&, const media::PreviewPtr&, Rate, const media::Work&);
std::vector<ClipAudioReport> analyzeAudio(const Sequence&, const media::PreviewMap&, const media::Work&);
std::vector<ClipVisualReport> analyzeVisuals(const Sequence&, const media::PreviewMap&, const media::Work&);
Edits matchSequenceColor(const Sequence&, const media::PreviewMap&, const media::Work&);
QString formatAudioSummary(const std::vector<ClipAudioReport>&);
QString formatVisualSummary(const std::vector<ClipVisualReport>&);
} // namespace aureon::creative

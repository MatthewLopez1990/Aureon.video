#pragma once
#include <array>
#include "Engine.hpp"
#include "core/edit/Speech.hpp"

namespace aureon::media {
struct Stems {
    QByteArray effects, music;
};
Stems splitSound(const QByteArray& pcm, const Work& work);
// Interleaved 16-bit stereo at 48 kHz, played at a percentage of its normal speed with the
// original pitch. Positions count samples of the retimed sound.
QByteArray stretch(const QByteArray& pcm, int speed, Sample first, Sample count);
// Extend interleaved 16-bit stereo 48 kHz PCM at its tail (atStart=false) or head (atStart=true)
// using WSOLA waveform-similarity overlap-add while preserving the original segment untouched.
QByteArray extendAudio(const QByteArray& pcm, Sample extraSamples, bool atStart, const Work& work = {});
// Join an extension PCM buffer onto the tail or head of original with a smooth equal-power splice.
QByteArray stitchAudioExtension(const QByteArray& original, const QByteArray& extension,
                                Sample extraSamples, bool atStart);
double momentary(const QByteArray& pcm, Sample start, Sample end);
// ITU-R BS.1770-4 gated integrated loudness in LUFS for interleaved 16-bit stereo 48 kHz PCM.
double integratedLoudness(const QByteArray& pcm, Sample start, Sample end);
// How much of a voice lies in its low, middle and high part, in dB against the whole. The parts are the
// ones a clip's equalizer changes.
std::array<double, 3> toneOf(const QByteArray& pcm);
// Normalize overall loudness and smoothly ride intra-clip drop-offs without pumping silence.
QByteArray levelAudioPcm(const QByteArray& pcm, double targetLufs = -16.0, double maxBoostDb = 12.0,
                         double maxCutDb = 12.0);
// Plan non-destructive clip gain plus sparse editable VolumeKey points to smooth drop-offs.
std::vector<VolumeKey> planClipLeveling(const QByteArray& pcm, Sample first, Sample end, Rate rate,
                                        int audioSpeed, double& clipGainOut, double targetLufs = -16.0);
// Level the audio track of inputPath into outputPath (-c:v copy for video). Returns false if silent.
bool normalizeAudioFile(const QString& inputPath, const QString& outputPath, bool audioOnly,
                        const Work& work, double targetLufs = -16.0);
// RMS from 0 to 1, levelsPerSecond readings a second.
std::vector<float> soundLevels(const QByteArray& pcm);
// How present the leading sound is at each reading, eased in ahead of it and out after it.
std::vector<float> presence(const std::vector<float>& levels);
} // namespace aureon::media

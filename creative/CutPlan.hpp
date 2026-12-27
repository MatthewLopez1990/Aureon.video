#pragma once
#include "core/edit/Speech.hpp"
#include "media/Composition.hpp"
#include <QJsonArray>
#include <QJsonObject>

namespace aureon::creative {
enum class Pace { Story, Highlights, Dialogue, Sweetener };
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
// All ranges are half-open offsets in sequence frames, relative to the
// visible picture part of a clip. No cut can reach into its trimmed handles.
struct Select {
    int clip;
    Span range;
    int volume = 100;
    QString title = {};
    bool logo = false;
};
using CutList = std::vector<Select>;
struct SampledFrame {
    int offset;
    QImage small;
    double quality;
};
struct CutSource {
    Clip clip;
    media::PreviewPtr preview;
    Span usable;
    std::vector<SampledFrame> samples;
    bool singleTake = false;
    // What this clip says, in the same offsets as the cuts.
    std::vector<Spoken> words = {};
};
struct Material {
    Rate rate;
    std::vector<CutSource> shots;
};
Material inspectCut(const Sequence&, const media::PreviewMap&, const media::Work&);
void hear(Material&, const Sequence&, const Speech&);
// One row per clip, or per select, of [first, end, words]. Encoded, it stays within `room`
// characters. When there is more speech than that, every row keeps its opening phrases.
QJsonArray spokenRows(const Material&, const CutList& selects, int room);
QList<QByteArray> editSheets(const Material&, const CutList& selects, bool detailed, const media::Work&);
CutList parseCut(const QByteArray&, const Material&, bool logo);
CutList reviewCut(const QByteArray&, const CutList&);
CutList finishCut(const Material&, const CutList&, Pace, int targetSeconds);
QJsonObject cutSchema(bool review);
std::vector<ClipAudioReport> analyzeAudio(const Sequence&, const media::PreviewMap&, const media::Work&);
std::vector<ClipVisualReport> analyzeVisuals(const Sequence&, const media::PreviewMap&, const media::Work&);
Edits matchSequenceColor(const Sequence&, const media::PreviewMap&, const media::Work&);
QJsonArray audioTelemetryJson(const std::vector<ClipAudioReport>&);
QJsonArray visualTelemetryJson(const std::vector<ClipVisualReport>&);
QString formatAudioSummary(const std::vector<ClipAudioReport>&);
QString formatVisualSummary(const std::vector<ClipVisualReport>&);
QJsonObject sweetenerSchema();
QString sweetenerInstructions(const QString& brief);
} // namespace aureon::creative

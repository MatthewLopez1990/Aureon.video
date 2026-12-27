#pragma once
#include "core/edit/Speech.hpp"
#include <QJsonObject>
#include <QStringList>
#include <functional>

namespace aureon::creative {
// One step of a change described in plain words. Clip numbers and seconds always refer to the cut
// the request was made about, whatever earlier steps have done to it.
struct EditStep {
    QString op;
    int clip = 0; // Counted from one. Zero is every clip, or the whole film for a fade.
    double value = 0, from = 0, to = 0;
    QString text = {};
    bool operator==(const EditStep&) const = default;
};
using EditSteps = QList<EditStep>;
struct ExtensionPlan {
    Id clip;
    int target = 2; // 0 video, 1 audio, 2 both
    bool atStart = false;
    int extraFrames = 0;
    int videoMode = 1;
    bool operator==(const ExtensionPlan&) const = default;
};
// What a request can talk about.
struct EditCut {
    Sequence sequence;
    Speech speech = {};
    std::map<Id, QString> names = {}; // By source.
    Id selected = {};
    int playhead = 0;
    // Pauses in a version of this cut. Needs the sound itself, so the caller supplies it.
    std::function<std::vector<Span>(const Sequence&, double seconds)> quiet = {};
    // Optional -16 LUFS drop-off audio leveling callback supplied by the desktop app.
    std::function<bool(const Sequence&, const Clip&, double targetLufs, double& clipGainOut,
                       std::vector<VolumeKey>& keysOut)>
        levelClip = {};
    // Optional color continuity callback supplied by the desktop app / CutPlan.
    std::function<Edits(const Sequence&)> matchColor = {};
    QString audioNotes = {};
    QString visualNotes = {};
};
struct Proposal {
    Id sequence;
    Revision base;
    Edits edits;
    Sequence after;
    QString summary, beforeLabel, afterLabel;
    QStringList affected;
    QStringList steps = {}, skipped = {};
    std::vector<ExtensionPlan> extensions = {};
};
// Main pictures in running order, then upper pictures, then separate sounds.
std::vector<Id> numberedClips(const Sequence&);
// The request with the clips and words it is about. This is everything an assistant sees.
QString describeCut(const EditCut&, const QString& request);
QString editInstructions();
QStringList editOperations();
EditSteps parseSteps(const QJsonObject&);
// Reads common requests on this computer, without a language model.
EditSteps readRequest(const QString& request, const EditCut&);
Proposal planEdit(const EditCut&, const EditSteps&);
} // namespace aureon::creative

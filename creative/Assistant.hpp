#pragma once
#include "EditRequest.hpp"
#include "providers/Remote.hpp"
#include <QPair>

namespace aureon::creative {
struct AssetDraft {
    QString kind, name, notes;
};
struct Suggestion {
    QString kind, text, action;
    QList<ShotVersion> shots;
    QList<AssetDraft> assets;
    double seconds = .5;
    EditSteps steps = {};
};
struct AssetCue {
    QString alias, name, kind, traits;
};
struct ShotBrief {
    int count = 3;
    int seconds = 0;     // legacy total seconds hint (0 when user chose scenes/shots directly)
    int scenes = 1;      // 1..24 requested scenes
    int clipSeconds = 0; // 0 = vary freely per shot; 1..30 = builder's preferred clip length
    int minSeconds = 1;  // model min length hint
    int maxSeconds = 30; // model max length hint
    QList<AssetCue> assets;
    int durationStep = 1;
    QString aspectRatio = "16:9";
};
QPair<int, int> suggestPlanCounts(const QString& text, bool fullStory = true);
struct StorySection {
    QString heading, text;
};
QList<StorySection> outlineSections(const QString& story);
struct WritingPrompt {
    QString instruction, material;
    QJsonObject schema;
    QString structured() const;
    QString forBrowser() const;
};
int promptLimit(const QString& kind);
WritingPrompt writingPrompt(const QString& kind, const QString& text, ShotBrief brief = {});
Suggestion pastedSuggestion(const QString& kind, const QString& text, ShotBrief brief = {});
Suggestion parseSuggestion(const QString& kind, const QByteArray& json, ShotBrief brief = {});
Suggestion templateSuggestion(const QString& kind, const QString& text,
                              ShotBrief brief = {0, 0, 0, 0, 1, 30, {}});
Suggestion appleSuggestion(const QString& kind, const QString& text, const media::Work& work);
Suggestion ollamaSuggestion(const QString& kind, const QString& text, const QString& model,
                            const providers::Wire& wire, const media::Work& work, ShotBrief brief = {});
Proposal replacement(const ProjectView&, const Id& clip, const Id& source, int first, bool closeGap);
Proposal propose(const Sequence&, const Id& clip, const Suggestion&);
} // namespace aureon::creative

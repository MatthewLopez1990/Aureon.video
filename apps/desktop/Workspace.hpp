#pragma once
#include "creative/Clearing.hpp"
#include "creative/Listener.hpp"
#include "creative/Narrator.hpp"
#include "media/Composition.hpp"
#include "providers/Connections.hpp"
#include "storage/Project.hpp"
#include <QUrl>

namespace aureon::desktop {
struct Paths {
    QString sample, home, cache, preferences;
    std::shared_ptr<providers::Runtime> runtime = {};
    QString listener = {}; // Transcription helper. Empty uses the one beside the app.
};
constexpr auto placedScoreKey = "placed-score";
struct State {
    QString folder;
    ProjectView view;
    media::PreviewPtr preview;
    QString unavailable;
    media::PreviewMap sources;
    std::map<Id, QImage> posters;
    Id focus;
    bool jump = false;
    std::shared_ptr<creative::Book> production;
    std::shared_ptr<providers::Jobs> operations;
    Speech speech = {};
    QVariantMap metadata = {};
    QJsonArray motionDrafts = {};
    creative::Narration narration = {};
    creative::Clearing clearing = {};
    QString placedScore = {}; // The last score from a service that went into a cut.
};
struct Review {
    QString path;
    media::Info info;
    bool locate;
    int soundAt = 0;
    QImage untreated = {}, mapped = {};
    QString duplicate = {};
};

// Lives on the serialized project queue. Never accessed by QML or the playback worker.
class Workspace {
  public:
    explicit Workspace(Paths paths) : paths(std::move(paths)), engine(this->paths.cache) {}
    State create(const QString& name, const QString& parent);
    State open(const QString& path, const media::Work& work);
    State example(const media::Work& work);
    State keep(const creative::Take&, const creative::Book&, const media::Work&);
    State sample(const media::Work& work);
    Review review(const QString& file, bool locate, const media::Work& work) const;
    State accept(const Review&, bool copy, const media::Work& work);
    State edit(const Command&, const media::Work& work);
    State switchCut(const Id&, const media::Work&);
    // Listen to the sounds in this cut, or only to those with no transcript yet. Finished
    // sources are kept even when a later one is cancelled.
    State hear(const creative::Listener&, bool again, const media::Work&);
    // Replace the words of the given sources.
    State keepSpeech(const Speech&, const media::Work&, const std::vector<Id>& forget = {});
    Project& current();
    State refresh(const media::Work& work);
    void setEngine(media::Engine next) { engine = std::move(next); }
    void invalidate(const Id& id, const Id& clip);
    void save();
    void close();

  private:
    Edits located(const ProjectView& view) const;
    State load(ProjectView view, const media::Work& work);
    void readSpeech();
    void writeSpeech(const Speech&, const std::vector<Id>& forget = {});
    State add(const QString& file, Origin origin, bool locate, const media::Work& work, int soundAt = 0);
    State populate(const QString& name, const std::function<State()>& prepare, const media::Work& work);
    State firstImport(const QString& name, const QString& file, Origin origin, const media::Work& work);
    Paths paths;
    media::Engine engine;
    std::unique_ptr<Project> project;
    media::PreviewMap loaded;
    Speech speech;
    Revision speechVersion = 0;
    std::map<Id, QImage> posters;
    std::string cachedAudioSig;
    QByteArray cachedAudioPcm;
    Id failed;
};
} // namespace aureon::desktop

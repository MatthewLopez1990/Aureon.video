#pragma once
#include "GraphicDesk.hpp"
#include "Transport.hpp"
#include "Workspace.hpp"
#include <QSettings>
#include <QThreadPool>
#include <QVariantList>
#include <atomic>

namespace aureon::creative {
struct ExtensionPlan;
}
namespace aureon::desktop {
class Film;
class Dialogue;
class Studio final : public QObject {
    Q_OBJECT
    friend class Film;
    friend class Dialogue;
    friend class GraphicDesk;
    Q_PROPERTY(aureon::desktop::Transport* player READ player CONSTANT)
    Q_PROPERTY(QUrl home READ home CONSTANT)
    Q_PROPERTY(QUrl layoutFile READ layoutFile CONSTANT)
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QVariantMap lastExport READ lastExport NOTIFY receiptChanged)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
    Q_PROPERTY(bool occupied READ occupied NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool readOnly READ readOnly NOTIFY changed)
    Q_PROPERTY(bool isSample READ isSample NOTIFY changed)
    Q_PROPERTY(bool selected READ selected NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool canTrim READ canTrim NOTIFY changed)
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY changed)
    Q_PROPERTY(bool videoLocked READ videoLocked NOTIFY changed)
    Q_PROPERTY(bool audioLocked READ audioLocked NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QUrl folder READ folder NOTIFY changed)
    Q_PROPERTY(QString sourceName READ sourceName NOTIFY changed)
    Q_PROPERTY(QString sourceInfo READ sourceInfo NOTIFY changed)
    Q_PROPERTY(QString sourceLocation READ sourceLocation NOTIFY changed)
    Q_PROPERTY(QString format READ format NOTIFY changed)
    Q_PROPERTY(QString unavailable READ unavailable NOTIFY changed)
    Q_PROPERTY(QVariantMap filmCheck READ filmCheck NOTIFY filmChecked)
    Q_PROPERTY(qint64 revision READ revision NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int duration READ duration NOTIFY changed)
    Q_PROPERTY(int first READ first NOTIFY changed)
    Q_PROPERTY(int end READ end NOTIFY changed)
    Q_PROPERTY(double fps READ fps NOTIFY changed)
    Q_PROPERTY(QImage poster READ poster NOTIFY changed)
    Q_PROPERTY(int clipCount READ clipCount NOTIFY timelineChanged)
    Q_PROPERTY(int extent READ extent NOTIFY timelineChanged)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY changed)
    Q_PROPERTY(QStringList selectedIds READ selectedIds NOTIFY changed)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY changed)
    Q_PROPERTY(bool canRemoveSelected READ canRemoveSelected NOTIFY changed)
    Q_PROPERTY(QString selectedSourceId READ selectedSourceId NOTIFY changed)
    Q_PROPERTY(QVariantMap selectedPart READ selectedPart NOTIFY changed)
    Q_PROPERTY(QVariantList library READ library NOTIFY timelineChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY timelineChanged)
    Q_PROPERTY(QVariantList sequenceList READ sequenceList NOTIFY timelineChanged)
    Q_PROPERTY(QString sequenceId READ sequenceId NOTIFY timelineChanged)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY timelineChanged)
    Q_PROPERTY(QVariantList markerDetails READ markerDetails NOTIFY timelineChanged)
    Q_PROPERTY(bool canSplit READ canSplit NOTIFY splitChanged)
    Q_PROPERTY(bool canLink READ canLink NOTIFY changed)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(int pictureTracks READ pictureTracks CONSTANT)
    Q_PROPERTY(int soundTracks READ soundTracks CONSTANT)
    Q_PROPERTY(QVariantMap frame READ frame NOTIFY timelineChanged)
    Q_PROPERTY(QVariantMap captions READ captions NOTIFY timelineChanged)
    Q_PROPERTY(qint64 cacheBytes READ cacheBytes NOTIFY cacheChanged)
    Q_PROPERTY(int cacheLimit READ cacheLimit NOTIFY cacheChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY jobsChanged)
    Q_PROPERTY(QString job READ job NOTIFY jobsChanged)
    Q_PROPERTY(int progress READ progress NOTIFY jobsChanged)
    Q_PROPERTY(bool cancellable READ cancellable NOTIFY jobsChanged)
    Q_PROPERTY(bool exporting READ exporting NOTIFY jobsChanged)
    Q_PROPERTY(int renderProgress READ renderProgress NOTIFY jobsChanged)
    Q_PROPERTY(qint64 renderRevision READ renderRevision NOTIFY jobsChanged)
    Q_PROPERTY(bool canRecover READ canRecover NOTIFY errorChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString errorJob READ failedJob NOTIFY errorChanged)
    Q_PROPERTY(bool guideVisible READ guideVisible NOTIFY guideChanged)
    Q_PROPERTY(int guideStep READ guideStep NOTIFY guideChanged)
    Q_PROPERTY(bool importReady READ importReady NOTIFY reviewChanged)
    Q_PROPERTY(QString importName READ importName NOTIFY reviewChanged)
    Q_PROPERTY(QString importSummary READ importSummary NOTIFY reviewChanged)
    Q_PROPERTY(double canvasRatio READ canvasRatio NOTIFY timelineChanged)
    Q_PROPERTY(bool limiting READ limiting NOTIFY timelineChanged)
    Q_PROPERTY(QVariantList cropWarnings READ cropWarnings NOTIFY timelineChanged)
    Q_PROPERTY(bool hdr READ hdr NOTIFY reviewChanged)
    Q_PROPERTY(QImage untreated READ untreated NOTIFY reviewChanged)
    Q_PROPERTY(QImage mapped READ mapped NOTIFY reviewChanged)
    Q_PROPERTY(bool locating READ locating NOTIFY reviewChanged)
  public:
    explicit Studio(Paths paths, QObject* parent = nullptr);
    ~Studio() override;
    Film* film() const { return production.get(); }
    Dialogue* dialogue() const { return speech.get(); }
    GraphicDesk* graphics() const { return desk.get(); }
    Transport* player() { return &transport; }
    QUrl layoutFile() const { return QUrl::fromLocalFile(paths.preferences + ".layout.ini"); }
    QUrl home() const { return QUrl::fromLocalFile(paths.home); }
    const QString& previewDirectory() const { return paths.cache; }
    QVariantList recent() const { return projects; }
    QVariantMap lastExport() const;
    bool editing() const { return bool(state); }
    bool occupied() const { return state && state->view.media.has_value(); }
    bool ready() const { return state && state->preview; }
    bool readOnly() const { return state && state->view.readOnly; }
    bool isSample() const { return occupied() && file().origin == Origin::Sample; }
    bool selected() const { return chosen; }
    bool canUndo() const { return state && !readOnly() && state->view.canUndo; }
    bool canRedo() const { return state && !readOnly() && state->view.canRedo; }
    bool canTrim() const { return ready() && chosen && writableClip(); }
    bool hasAudio() const { return occupied() && state->view.sequence.hasAudio(); }
    bool videoLocked() const;
    bool audioLocked() const;
    int clipCount() const { return state ? int(state->view.sequence.clips.size()) : 0; }
    int extent() const;
    QString selectedId() const { return chosen ? QString::fromStdString(active) : QString(); }
    QStringList selectedIds() const;
    int selectedCount() const { return chosen ? int(selection.size()) : 0; }
    bool canRemoveSelected() const;
    QString selectedSourceId() const;
    QVariantMap selectedPart() const;
    QVariantList library() const;
    QVariantList tracks() const;
    QVariantList sequenceList() const;
    QString sequenceId() const {
        return state ? QString::fromStdString(state->view.sequence.id) : QString();
    }
    QVariantList markers() const;
    bool canSplit() const;
    bool canLink() const;
    bool canPaste() const { return !copiedClips.empty() && state && !readOnly(); }
    int pictureTracks() const { return videoTracks; }
    int soundTracks() const { return audioTracks; }
    QVariantMap frame() const;
    QVariantMap captions() const;
    QString title() const;
    QUrl folder() const { return state ? QUrl::fromLocalFile(state->folder) : QUrl{}; }
    QString sourceName() const;
    QString sourceInfo() const;
    QString sourceLocation() const;
    QString format() const;
    QString unavailable() const { return state ? state->unavailable : QString(); }
    qint64 revision() const { return state ? state->view.sequence.revision : 0; }
    int total() const { return occupied() ? clip().available(rate()) : 0; }
    int first() const { return occupied() ? clip().lead().range.first : 0; }
    int end() const { return occupied() ? clip().lead().range.end : 0; }
    int duration() const { return state ? state->view.sequence.length() : 0; }
    double fps() const { return rate().fps(); }
    QImage poster() const;
    Q_INVOKABLE QImage thumbnail(const QString& id) const;
    media::PreviewPtr preview(const QString& source = {}) const;
    Q_INVOKABLE QVariantList visibleParts(int first, int last) const;
    Q_INVOKABLE void selectClip(const QString& id);
    Q_INVOKABLE void selectAllClips();
    Q_INVOKABLE void selectTrack(bool audio, int lane);
    Q_INVOKABLE void addTrack(bool audio);
    Q_INVOKABLE void removeTrack(bool audio, int index);
    Q_INVOKABLE void shiftTrack(bool audio, int from, int to);
    Q_INVOKABLE void labelTrack(bool audio, int index, const QString& name, int color);
    Q_INVOKABLE void resetTracks(bool audio, const QString& setting);
    Q_INVOKABLE void placeOnTracks(const QString& source, int start, int length, int video, int audio);
    Q_INVOKABLE void toggleClipSelection(const QString& id);
    Q_INVOKABLE void selectRangeTo(const QString& id);
    Q_INVOKABLE void splitAt(int frame);
    Q_INVOKABLE void splitClipAt(const QString& clipId, int frame);
    Q_INVOKABLE void nudgeSelected(int deltaFrames);
    Q_INVOKABLE void moveSelectedTrack(int deltaLane);
    Q_INVOKABLE void applyTransitionToSelected(const QString& kind, int frames);
    Q_INVOKABLE void seekMarker(int direction);
    Q_INVOKABLE void removeSelected(bool ripple);
    Q_INVOKABLE void moveTo(int at, int video, int audio, qint64 expected);
    Q_INVOKABLE void setSoundRange(int first, int end, int at, int lane);
    Q_INVOKABLE void setPictureRange(int first, int end, int at, int lane);
    Q_INVOKABLE void separateSound();
    Q_INVOKABLE void separateSoundFor(const QString& clipId);
    Q_INVOKABLE QVariantList linkCandidates(const QString& clipId = {}) const;
    Q_INVOKABLE void linkClips(const QString& firstId, const QString& secondId);
    Q_INVOKABLE void linkSelected();
    Q_INVOKABLE void matchCut(bool color, bool separate, bool smooth, bool muteMusic,
                              bool score = false);
    Q_INVOKABLE void setLevels(int pictureIn, int pictureOut, int soundIn, int soundOut, double gain);
    Q_INVOKABLE void setClipFades(const QString& clipId, int target, int fadeIn, int fadeOut);
    Q_INVOKABLE void applyTransition(const QString& clipId, const QString& kind, const QString& zone,
                                     int frames);
    Q_INVOKABLE void extendClipLocally(const QString& clipId, int target, bool atStart, int extraFrames,
                                       int videoMode, bool ripple);
    Q_INVOKABLE void applyClipExtension(const QString& clipId, const QString& takeId, int target,
                                        bool atStart, int extraFrames, bool ripple);
    // Problems to look at before this version of the cut goes out. Runs behind the editor.
    QVariantMap filmCheck() const;
    Q_INVOKABLE void checkFilm();
    Q_INVOKABLE void applyFinding(const QString& token);
    void stopFilmCheck();
    Q_INVOKABLE void limitMix();
    Q_INVOKABLE void matchLoudness();
    // Look for frames that break the motion. The answer arrives in shotInspected.
    Q_INVOKABLE void inspectShot(const QString& clipId);
    Q_INVOKABLE void smoothShot(const QString& clipId, const QVariantList& frames);
    Q_INVOKABLE void applyShotEdit(const QString& takeId);
    QVariantList cropWarnings() const;
    double canvasRatio() const {
        if (!ready())
            return 1.;
        auto size = media::Timeline{state->folder, state->view.sequence, state->view.library}.canvas();
        return double(size.width()) / size.height();
    }
    bool limiting() const { return state && state->view.sequence.limiter; }
    bool hdr() const { return pending && !pending->info.transfer.isEmpty(); }
    QImage untreated() const { return pending ? pending->untreated : QImage(); }
    QImage mapped() const { return pending ? pending->mapped : QImage(); }
    Q_INVOKABLE void dip(int start, int end, int edge, double level);
    Q_INVOKABLE void dragVolume(int original, int frame, double level);
    Q_INVOKABLE void setClipGain(const QString& clipId, double gain);
    Q_INVOKABLE void setClipPan(const QString& clipId, double pan);
    Q_INVOKABLE void volumeKeyFor(const QString& clipId, int frame, double gain, bool remove = false);
    Q_INVOKABLE void dragVolumeFor(const QString& clipId, int original, int frame, double gain);
    Q_INVOKABLE void shiftVolumeSegment(const QString& clipId, int leftFrame, int rightFrame,
                                        double deltaGain);
    Q_INVOKABLE void addVolumeKeyAtPlayhead();
    Q_INVOKABLE void addMotionKeyAtPlayhead();
    Q_INVOKABLE void moveMotionKey(const QString& clipId, int originalFrame, int newFrame);
    Q_INVOKABLE void levelClipAudio(const QString& clipId);
    Q_INVOKABLE void audioOptions(bool bypass, bool noise, bool limiter);
    Q_INVOKABLE double loudness() const;
    Q_INVOKABLE void appendMedia(const QStringList& ids);
    Q_INVOKABLE void organizeMedia(const QVariantList& changes);
    Q_INVOKABLE void selectSourceClips(const QString& source);
    Q_INVOKABLE void catalogue(const QString& id, const QString& bin, const QString& tags);
    Q_INVOKABLE void relinkCard(const QUrl& folder);
    Q_INVOKABLE void interview(const QString& cameraA, const QString& cameraB, const QString& recorder);
    Q_INVOKABLE void switchAngle(int start, int end);
    Q_INVOKABLE void verticalCut();
    Q_INVOKABLE void fillRange(const QString& source, int first, int end, bool overlay);
    Q_INVOKABLE void volumeKey(int frame, double gain, bool remove = false);
    Q_INVOKABLE void applyClipSound(const QString& clipId, const QVariantMap& sound);
    Q_INVOKABLE void equalize(double low, double mid, double high);
    Q_INVOKABLE void setSound(double gain, double pan, int fadeIn, int fadeOut);
    Q_INVOKABLE void setTrack(int lane, bool mute, bool solo, double gain, double pan);
    Q_INVOKABLE void toggleTrack(bool audio, int lane, const QString& action);
    Q_INVOKABLE void setGrade(const QString& clipId, const QVariantMap& grade);
    Q_INVOKABLE void setLook(double exposure, double contrast, double temperature, double saturation,
                             double midtones, int fadeIn, int fadeOut, int blend);
    Q_INVOKABLE void setKey(int frame, double x, double y, double scale, double opacity);
    Q_INVOKABLE void removeKey(int frame);
    Q_INVOKABLE void trimToPlayhead(bool start, bool ripple);
    Q_INVOKABLE void seekCut(int direction);
    Q_INVOKABLE void setSpeed(int percent, bool ripple = true);
    Q_INVOKABLE QVariantMap durationFit(int frames, bool ripple) const;
    Q_INVOKABLE void applyDurationFit(const QString& clip, int frames, bool ripple, qint64 revision);
    Q_INVOKABLE void setDissolve(int frames);
    Q_INVOKABLE void setDissolveFor(const QString& clipId, int frames, bool includeAudio = false);
    Q_INVOKABLE void setAudioCrossfade(const QString& clipId, int frames);
    Q_INVOKABLE void rearrange(const QString& id, int at, qint64 expected);
    // Move to a free place, or trade places with the clips dropped onto.
    Q_INVOKABLE void dropClip(int at, int video, int audio, qint64 expected);
    Q_INVOKABLE void closeGap(int frame);
    Q_INVOKABLE void copySelected();
    Q_INVOKABLE void cutSelected(bool ripple);
    Q_INVOKABLE void paste();
    Q_INVOKABLE void duplicateSelected();
    Q_INVOKABLE void pasteGrade(bool everywhere);
    Q_INVOKABLE void setFrame(int width, int height, bool fill);
    Q_INVOKABLE void setCaptions(const QVariantMap& style);
    Q_INVOKABLE void setDuck(int lane, double amount);
    Q_INVOKABLE QVariantList exportSizes() const;
    Q_INVOKABLE QUrl suggestedStill() const;
    Q_INVOKABLE void saveFrame(const QUrl& destination);
    QVariantList markerDetails() const;
    Q_INVOKABLE QVariantMap precisionView(const QString& mode, int shift) const;
    Q_INVOKABLE int requestTrimFrames(const QVariantList& stills);
    Q_INVOKABLE void applyPrecision(const QString& id, const QString& mode, int delta, qint64 version);
    Q_INVOKABLE void saveMarker(int from, int to, const QString& name, int color, qint64 base);
    Q_INVOKABLE void detectRhythm(int firstFrame, int endFrame);
    Q_INVOKABLE QVariantMap rhythmGrid(const QVariantMap& settings) const;
    Q_INVOKABLE void applyRhythm(const QVariantMap& settings);
    Q_INVOKABLE void markAt(int frame);
    Q_INVOKABLE bool hasMarker(int frame) const;
    Q_INVOKABLE int snap(int frame, int tolerance, const QString& omit) const;
    Q_INVOKABLE void duplicateSequence(const QString& name);
    Q_INVOKABLE void switchCut(const QString& id);
    Q_INVOKABLE void place(const QString& source, const QString& mode, int first = 0, int length = 0);
    Q_INVOKABLE void trimRange(int first, int end, bool ripple, qint64 revision);
    Q_INVOKABLE void previewEdge(int frame);
    Q_INVOKABLE QVariantMap transformAt(int frame) const;
    Q_INVOKABLE QVariantList histogram(int channel = 0) const;
    Q_INVOKABLE double meter(int channel) const;
    bool busy() const { return processing; }
    QString job() const { return activity; }
    int progress() const { return percent; }
    bool cancellable() const { return mayStop; }
    bool exporting() const { return rendering; }
    int renderProgress() const { return renderPercent; }
    qint64 renderRevision() const { return pinned; }
    bool canRecover() const { return !problem.isEmpty() && !recoveryFolder.isEmpty() && !editing(); }
    QString error() const { return problem; }
    QString failedJob() const { return errorJob; }
    int guideStep() const { return step; }
    bool guideVisible() const { return guided && editing() && !readOnly() && unavailable().isEmpty(); }
    bool importReady() const { return bool(pending); }
    bool locating() const { return pending && pending->locate; }
    QString importName() const;
    QString importSummary() const;
    Q_INVOKABLE QString timecode(int position) const;
    Q_INVOKABLE QString seconds(int frames) const;
    Q_INVOKABLE QUrl suggestedMovie() const;
    Q_INVOKABLE QUrl availableMovie(const QString& extension) const;
    Q_INVOKABLE QUrl movieFolder(const QUrl& file) const;
    Q_INVOKABLE QUrl movieFormat(const QUrl& file, const QString& extension) const;
    Q_INVOKABLE QString localPath(const QUrl&) const;
    Q_INVOKABLE void createProject(const QString& name, const QUrl& parent);
    Q_INVOKABLE void trySample();
    Q_INVOKABLE void example();
    Q_INVOKABLE void openProject(const QUrl& location);
    Q_INVOKABLE void closeProject();
    Q_INVOKABLE void forget(const QUrl& location);
    Q_INVOKABLE void reviewImport(const QUrl& path, bool locate = false, int soundAt = -1);
    Q_INVOKABLE void drop(const QUrl& path);
    Q_INVOKABLE void dropAll(const QList<QUrl>& files);
    Q_INVOKABLE void acceptImport(bool copy);
    Q_INVOKABLE void discardImport();
    Q_INVOKABLE void select(bool on);
    Q_INVOKABLE void trim(int first, int end, qint64 revision);
    Q_INVOKABLE void lockLane(bool audio, bool locked);
    Q_INVOKABLE void removeClip();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    qint64 cacheBytes() const { return previewBytes; }
    int cacheLimit() const { return limitGiB; }
    Q_INVOKABLE void inspectStorage();
    Q_INVOKABLE void clearUnused();
    Q_INVOKABLE void setCacheLimit(int gibibytes);
    Q_INVOKABLE void save();
    Q_INVOKABLE void collectAt(const QUrl& parent);
    Q_INVOKABLE void recoverBackup();
    // A short side of zero keeps the size of the first source.
    Q_INVOKABLE void exportMovie(const QUrl& destination, int shortSide = 0);
    Q_INVOKABLE void writeHandoff(const QUrl& destination, const QString& format);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void skipGuide();
    Q_INVOKABLE void resumeGuide();
    Q_INVOKABLE void replayGuide();
    Q_INVOKABLE void guideBack();
    Q_INVOKABLE void nextHint();
  signals:
    void projectCreated();
    void changed();
    void cacheChanged();
    void timelineChanged();
    void splitChanged();
    void clipboardChanged();
    void jobsChanged();
    void reviewChanged();
    void guideChanged();
    void errorChanged();
    void recentChanged();
    void receiptChanged();
    void notice(QString text);
    void shotInspected(QVariantMap report);
    void filmChecked();
    void rhythmFound(QVariantMap report);
    void trimFramesReady(int request, QVariantList pictures);
    void copyReady(QUrl project);
    void exportReady(QUrl movie, qint64 revision, int frames);

  private:
    void placeRemake(const Id& id, const QString& source, const QString& takeId);
    using Finish = std::function<void()>;
    using Task = std::function<Finish(Workspace&, const media::Work&)>;
    void run(QString label, bool cancellable, Task task, bool pause = true, Finish failed = {});
    void publish(State update);
    media::Engine mediaEngine() const;
    void reviewCache(qint64 limit, int choice);
    void dispatch(Operation action, Id focus = {}, bool jump = false, Finish after = {});
    struct Destinations {
        int video, audio;
    };
    void placeWithResult(const QString& source, const QString& mode, int start, int length, Finish after,
                         std::optional<Destinations> target = {});
    const Clip& clip() const;
    const Clip* underPlayhead(int frame) const;
    void insertCopy(Clip copy, int at);
    void insertCopies(const std::vector<Clip>& copies, int targetAt);
    std::vector<const Clip*> selectedUnlockedClips() const;
    const MediaFile& file() const;
    Id active;
    std::vector<Id> selection;
    QString errorJob;
    void fail(const QString& message, const QString& jobId = {});
    void remember();
    void syncGuide();
    bool writableClip() const;
    Rate rate() const;
    static State extendClipInWorkspace(Workspace& w, const media::Engine& engine, const Sequence& seq,
                                       const Library& library, const media::PreviewMap& sources,
                                       const Id& clipId, int target, bool atStart, int extraFrames,
                                       int videoMode, bool ripple, const media::Work& work);
    // Extensions make footage one at a time, after the rest of a request is already saved.
    struct Extended {
        State state;
        QString stopped = {}; // Why the remaining extensions were not made.
    };
    static Extended extendInTurn(Workspace& w, const media::Engine& engine, State saved,
                                 const media::PreviewMap& sources,
                                 const std::vector<creative::ExtensionPlan>& plans,
                                 const media::Work& work);
    void publish(Extended result);

    QVariantList cropReport;
    QString reportCut;
    std::vector<Clip> copiedClips;
    std::unique_ptr<Film> production;
    std::unique_ptr<Dialogue> speech;
    std::unique_ptr<GraphicDesk> desk;
    Paths paths;
    QSettings settings;
    QVariantList projects;
    Transport transport;
    Workspace workspace;
    QThreadPool writer, renders, inspectors;
    std::atomic_int trimRequest{0};
    media::Work operation, renderWork, inspection, checking;
    void invalidateFilmCheck();
    QVariantMap checkReport;
    QMap<QString, Edit> checkedFixes;
    std::pair<QString, qint64> checkedCut;
    std::optional<State> state;
    std::optional<Review> pending;
    QStringList queuedImports; // Added after the reviewed file, with the same choice.
    QString activity, problem, recoveryFolder;
    qint64 previewBytes = 0;
    int limitGiB = 4;
    qint64 pinned = 0;
    mutable qint64 histogramKey = 0;
    mutable std::array<QVariantList, 4> histogramCache;
    int step = 0, percent = 0, renderPercent = 0;
    bool guided = true, chosen = false, processing = false, mayStop = false, rendering = false;
};
// The name an editor sees for a clip: its label, or its file without the extension.
QString clipName(const Clip& clip, const Library& library);
bool planCutTransition(const Sequence& seq, const Clip* videoTarget, const Clip* audioTarget,
                       bool wantVideo, bool wantAudio, int requestedFrames, Edits& edits,
                       QString& noticeOut, QString& errorOut);
} // namespace aureon::desktop

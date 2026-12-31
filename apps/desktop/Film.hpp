#pragma once
#include "Transport.hpp"
#include "creative/Assembly.hpp"
#include "creative/Clearing.hpp"
#include "creative/Listener.hpp"
#include "creative/Narrator.hpp"
#include "creative/Score.hpp"
#include "creative/ShotFix.hpp"
#include "providers/Connections.hpp"
#include <QMap>
#include <QSet>
#include <QThreadPool>
#include <QUrl>
#include <QVariantList>
#include <QTemporaryDir>

namespace aureon::desktop {
class Studio;
class Workspace;
struct State;
struct Cleared;
inline QString referenceModeName(providers::ReferenceMode mode) {
    switch (mode) {
    case providers::ReferenceMode::References:
        return "references";
    case providers::ReferenceMode::StartFrame:
        return "start";
    case providers::ReferenceMode::VideoContinue:
        return "continue";
    case providers::ReferenceMode::VideoEdit:
        return "edit";
    default:
        return "none";
    }
}
class Film final : public QObject {
    Q_OBJECT
    friend class GraphicDesk;
    Q_PROPERTY(QVariantMap sharedDirection READ sharedDirection NOTIFY updated)
    Q_PROPERTY(bool online READ online WRITE setOnline NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList videoProviders READ videoProviders CONSTANT)
    Q_PROPERTY(QVariantList imageCatalog READ imageCatalog NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList videoCatalog READ videoCatalog NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList subscriptions READ subscriptions NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList writers READ writers NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList composers READ composers NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantMap score READ score NOTIFY scoreChanged)
    Q_PROPERTY(QVariantMap scoring READ scoring NOTIFY scoringChanged)
    Q_PROPERTY(QVariantList performers READ performers CONSTANT)
    Q_PROPERTY(QVariantMap narration READ narration NOTIFY narrationChanged)
    Q_PROPERTY(QVariantList readyVoices READ readyVoices CONSTANT)
    Q_PROPERTY(QVariantMap defaults READ defaults NOTIFY connectionsChanged)
    Q_PROPERTY(bool setupNeeded READ setupNeeded NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantMap writingReview READ writingReview NOTIFY writingReviewChanged)
    Q_PROPERTY(double budget READ budget WRITE setBudget NOTIFY connectionsChanged)
    Q_PROPERTY(bool autoLevelAudio READ autoLevelAudio WRITE setAutoLevelAudio NOTIFY connectionsChanged)
    Q_PROPERTY(QString aspectRatio READ aspectRatio WRITE setAspectRatio NOTIFY updated)
    Q_PROPERTY(QVariantList aspectRatios READ aspectRatios CONSTANT)
    Q_PROPERTY(QVariantMap referenceRoute READ referenceRoute NOTIFY connectionsChanged)
    Q_PROPERTY(int targetSeconds READ targetSeconds WRITE setTargetSeconds NOTIFY planningChanged)
    Q_PROPERTY(QVariantMap forecast READ forecast NOTIFY planningChanged)
    Q_PROPERTY(bool textPlan READ textPlan WRITE setTextPlan NOTIFY planningChanged)
    Q_PROPERTY(bool canPlanShots READ canPlanShots NOTIFY planningChanged)
    Q_PROPERTY(QVariantMap batch READ batch NOTIFY jobsChanged)
    Q_PROPERTY(QVariantMap spending READ spending NOTIFY jobsChanged)
    Q_PROPERTY(bool pendingRemote READ pendingRemote NOTIFY jobsChanged)
    Q_PROPERTY(QVariantMap suggestion READ suggestion NOTIFY suggestionChanged)
    Q_PROPERTY(QVariantMap change READ change NOTIFY changeChanged)
    Q_PROPERTY(QVariantMap assembly READ assembly NOTIFY assemblyChanged)
    Q_PROPERTY(QStringList scripts READ scripts NOTIFY updated)
    Q_PROPERTY(QString script READ script NOTIFY updated)
    Q_PROPERTY(QVariantList assets READ assets NOTIFY updated)
    Q_PROPERTY(QVariantList shots READ shots NOTIFY updated)
    Q_PROPERTY(QVariantList takes READ takes NOTIFY updated)
    Q_PROPERTY(QVariantList covers READ covers NOTIFY updated)
    Q_PROPERTY(int coverJobs READ coverJobs NOTIFY jobsChanged)
    Q_PROPERTY(QString historyIssue READ historyIssue NOTIFY jobsChanged)
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY jobsChanged)
    Q_PROPERTY(QVariantList clipWork READ clipWork NOTIFY clipWorkChanged)
    Q_PROPERTY(QVariantMap review READ review NOTIFY reviewChanged)
    Q_PROPERTY(bool working READ working NOTIFY jobsChanged)
    Q_PROPERTY(bool videoWorking READ videoWorking NOTIFY jobsChanged)
    Q_PROPERTY(QVariantList imageJobs READ imageJobs NOTIFY jobsChanged)
    Q_PROPERTY(QString activeJob READ activeJob NOTIFY jobsChanged)
    Q_PROPERTY(int progress READ progress NOTIFY jobsChanged)
    Q_PROPERTY(bool pair READ pair NOTIFY comparisonChanged)
    Q_PROPERTY(bool soundOnly READ soundOnly NOTIFY comparisonChanged)
    Q_PROPERTY(bool comparing READ comparing NOTIFY comparisonChanged)
    Q_PROPERTY(QImage left READ left NOTIFY framesChanged)
    Q_PROPERTY(QImage right READ right NOTIFY framesChanged)
    Q_PROPERTY(int compareAt READ compareAt NOTIFY framesChanged)
    Q_PROPERTY(int compareLength READ compareLength NOTIFY comparisonChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY framesChanged)
    Q_PROPERTY(QVariantMap shaping READ shaping NOTIFY shapingChanged)
    Q_PROPERTY(aureon::desktop::Transport* shapePlayer READ shapePlayer NOTIFY shapePlayerChanged)
  public:
    explicit Film(Studio& owner);
    ~Film() override;
    const creative::Book& currentBook() const { return book; }
    bool online() const { return runtime->gate->load(); }
    void setOnline(bool enabled);
    QVariantMap sharedDirection() const;
    Q_INVOKABLE void shareDirection(const QString& look, const QString& narrator, bool music);
    double budget() const;
    void setBudget(double dollars);
    bool autoLevelAudio() const;
    void setAutoLevelAudio(bool enabled);
    QString aspectRatio() const;
    void setAspectRatio(const QString& ratio);
    QVariantList aspectRatios() const;
    QVariantMap referenceRoute() const;
    int targetSeconds() const;
    void setTargetSeconds(int seconds);
    QVariantMap forecast() const;
    bool canPlanShots() const;
    bool textPlan() const;
    void setTextPlan(bool enabled);
    Q_INVOKABLE QString detachPictures(const QString& text, const QString& alias = {}) const;
    Q_INVOKABLE QString editDraftShot(int index, const QString& title, const QString& scene,
                                      const QString& text, int seconds);
    Q_INVOKABLE void skipAssets();
    Q_INVOKABLE QVariantMap suggestCounts(const QString& text, bool fullStory = true) const;
    Q_INVOKABLE void planShots(const QString& text, const QString& service, const QString& model,
                               int scenes, int shots, int clipSeconds = 0);
    Q_INVOKABLE QString setDraftDirection(int index, const QString& text);
    Q_INVOKABLE void setDraftShotSeconds(int index, int seconds);
    Q_INVOKABLE void fitDraftLengths();
    Q_INVOKABLE void setShotSeconds(const QString& id, int seconds);
    Q_INVOKABLE QStringList viewNames(const QString& kind, const QString& notes,
                                      const QString& existing = {}) const;
    Q_INVOKABLE QVariantMap estimate(const QString& route, int count, int seconds = 0,
                                     bool sound = false) const;
    Q_INVOKABLE void createReference(const QString& kind, const QString& name, const QString& notes,
                                     const QString& model, const QString& existing = {});
    Q_INVOKABLE void createShotVideo(const QString& shot, const QString& name, const QString& prompt,
                                     int seconds, const QString& model, const QString& scene = {},
                                     bool sound = false);
    Q_INVOKABLE QString shotIssueFor(const QString& model, const QString& prompt, int seconds) const;
    Q_INVOKABLE void directView(const QString& asset, const QString& view, const QString& details,
                                const QString& model = {}, bool matchFront = false);
    Q_INVOKABLE void generateAllImages(const QString& model);
    Q_INVOKABLE void generateViews(const QString& asset, const QString& model, const QString& view = {});
    Q_INVOKABLE QVariantMap matchVideos(const QString& scope, const QString& id, bool sound,
                                        bool economy, bool continuity = false,
                                        const QString& direction = {}, const QString& styleId = {});
    Q_INVOKABLE void generateMatched(const QString& token);
    Q_INVOKABLE void discardMatches() { matches.reset(); }
    Q_INVOKABLE void generateVideos(const QString& model, const QString& shot = {},
                                    const QString& style = {}, bool sound = false);
    Q_INVOKABLE void generateSuggestion(const QString& model);
    Q_INVOKABLE void removeView(const QString& version);
    Q_INVOKABLE void removeTake(const QString& id);
    QVariantMap batch() const;
    Q_INVOKABLE void stopBatch();
    QVariantList accounts() const { return connections.list(); }
    QVariantList videoProviders() const;
    QVariantList videoCatalog() const;
    QVariantList imageCatalog() const;
    Q_INVOKABLE void prepareFalModel(const QString& endpoint, const QString& category);
    Q_INVOKABLE QVariantMap configureFalModel(const QString& endpoint, const QString& input);
    Q_INVOKABLE void fetchFalPage(const QString& category, const QString& cursor);
    QVariantList subscriptions() const;
    QVariantList writers() const;
    QVariantMap defaults() const;
    bool setupNeeded() const;
    Q_INVOKABLE void finishSetup();
    Q_INVOKABLE void prefer(const QString& task, const QString& model);
    Q_INVOKABLE void connectPlan(const QString& service);
    Q_INVOKABLE void disconnectPlan(const QString& service);
    Q_INVOKABLE void setHandoff(const QString& service, bool enabled);
    Q_INVOKABLE void refreshClients();
    Q_INVOKABLE void checkConnection(const QString& provider, const QString& name);
    QVariantMap spending() const;
    bool pendingRemote() const;
    Q_INVOKABLE void saveConnection(const QString& provider, const QString& name, const QString& host,
                                    const QString& token);
    Q_INVOKABLE void removeConnection(const QString& provider, const QString& name);
    Q_INVOKABLE void selectAccount(const QString& provider, const QString& name);
    Q_INVOKABLE void checkReceipt(const QString& operation, const QString& remote);
    Q_INVOKABLE void confirmCharge(const QString& id, double dollars);
    void reset(const State* state);
    QStringList scripts() const { return book.scripts; }
    QVariantMap suggestion() const;
    QVariantMap change() const;
    Q_INVOKABLE void quickEdit(const QString& brief, bool useAstra, const QUrl& logo,
                               const QString& pacing = "story", int seconds = 0, bool keepShots = false,
                               bool score = false);
    // Original music for the open cut: its title and what it says about itself, or nothing.
    QVariantMap score() const;
    QVariantList composers() const;
    // Who can play a score. Empty is the orchestra in the app, and anyone else is paid by the minute.
    QVariantList performers() const;
    // Whether the shots play without their own music, and how a score from a service is going.
    QVariantMap scoring() const;
    Q_INVOKABLE QVariantMap estimateScore(const QString& performer) const;
    // Writes one score for the open cut. `clear` takes the music out of its shots first, so nothing plays under it.
    Q_INVOKABLE void makeScore(const QString& direction, const QString& service, bool revise = false, const QString& performer = {}, bool clear = true);
    Q_INVOKABLE void placeScore();
    Q_INVOKABLE void takeMusicOut();
    Q_INVOKABLE void ownMusic();
    // One voice for every line of the open cut: what each line says, who says it, and how recording is going.
    // A voice is {route}, with the name of a ready-made one or the line whose speaker should say them all.
    QVariantMap narration() const;
    QVariantList readyVoices() const;
    Q_INVOKABLE void readNarration();
    Q_INVOKABLE QVariantMap estimateNarration(const QVariantList& lines, const QVariantMap& voice) const;
    Q_INVOKABLE void recordNarration(const QVariantList& lines, const QVariantMap& voice);
    Q_INVOKABLE void originalVoices();
    QVariantMap assembly() const;
    Q_INVOKABLE QVariantList storySections() const;
    Q_INVOKABLE void assist(const QString& kind, const QString& text, const QString& service,
                            const QString& model, int seconds = 0);
    QVariantMap writingReview() const;
    Q_INVOKABLE void approveWriting(const QString& pasted = {});
    Q_INVOKABLE void discardWriting();
    Q_INVOKABLE void discardSuggestion();
    Q_INVOKABLE void acceptSuggestion(const QString& text);
    Q_INVOKABLE void previewChange(const QString& name, double seconds);
    Q_INVOKABLE void discardChange();
    Q_INVOKABLE void tryChange(bool after);
    Q_INVOKABLE void applyChange(bool duplicate);
    Q_INVOKABLE void planAssembly(bool buildReady = false);
    Q_INVOKABLE void discardAssembly();
    Q_INVOKABLE void createAssembly(bool useWinterSample = false);
    QString script() const { return book.scriptText(); }
    QVariantList assets() const;
    QVariantList shots() const;
    QVariantList takes() const;
    QString historyIssue() const { return queue.issue; }
    QVariantList jobs() const;
    // What is being made for clips of the open cut: waiting, making, attention, ready or failed.
    QVariantList clipWork() const;
    Q_INVOKABLE void dismissWork(const QString& jobId);
    QVariantMap review() const;
    bool working() const;
    bool videoWorking() const;
    Q_INVOKABLE bool videoSlotBusy(const QString& model) const;
    QVariantList imageJobs() const;
    QString activeJob() const;
    int progress() const;
    bool pair() const { return bool(secondPlayer); }
    bool soundOnly() const { return audioOnly; }
    bool comparing() const { return bool(firstPlayer); }
    bool playing() const { return firstPlayer && firstPlayer->playing(); }
    QImage left() const { return firstPlayer ? firstPlayer->picture() : QImage{}; }
    QImage right() const { return secondPlayer ? secondPlayer->picture() : QImage{}; }
    int compareAt() const { return firstPlayer ? firstPlayer->position() : 0; }
    int compareLength() const { return span; }
    Q_INVOKABLE QVariantList motionHistory() const;
    Q_INVOKABLE QVariantMap recoverMotion(const QString& id);
    Q_INVOKABLE void saveMotionDraft(const QVariantMap& design, const QString& resume = {});
    Q_INVOKABLE QVariantMap updateMotionPictures(const QString& brief, const QString& json);
    Q_INVOKABLE QVariantMap motionPlan(const QString& brief, const QString& takeId = {});
    Q_INVOKABLE QVariantMap readMotionPlan(const QString& json, int seconds) const;
    Q_INVOKABLE void requestMotionFrame(const QString& json, int frame, int seconds, int seed);
    Q_INVOKABLE QVariantMap motionWriterReview(const QString& service, const QString& brief, int seconds,
                                               const QString& json);
    Q_INVOKABLE void approveMotionWriter(const QString& token);
    Q_INVOKABLE void closeMotion();
    Q_INVOKABLE void renderMotion(const QVariantMap& design);
    Q_INVOKABLE void motionStartFrames(const QVariantMap& design, const QVariantMap& options);
    Q_INVOKABLE void storeScript(const QString& text);
    Q_INVOKABLE void restoreScript(const QString& text);
    Q_INVOKABLE void addAsset(const QString& kind, const QString& name, const QString& notes);
    Q_INVOKABLE void editAsset(const QString& id, const QString& name, const QString& notes);
    Q_INVOKABLE QVariantList shotHistory(const QString& id) const;
    Q_INVOKABLE void restoreShot(const QString& id, int version);
    Q_INVOKABLE void importView(const QString& asset, const QString& name, const QUrl& file);
    Q_INVOKABLE void approveView(const QString& version);
    Q_INVOKABLE QVariantList views(const QString& asset) const;
    Q_INVOKABLE QVariantList refs(const QString& shot) const;
    Q_INVOKABLE QVariantMap resolve(const QString& prompt, const QString& routeId = {}, bool sound = false) const;
    Q_INVOKABLE QString pictureCue(const QString& id, const QString& direction) const;
    Q_INVOKABLE QString referenceForShot(const QString& id, const QString& direction) const;
    Q_INVOKABLE void variant(const QString& id, const QString& title, const QString& prompt, bool lock);
    Q_INVOKABLE void gapShot(const QString& prompt, int seconds, const QString& model);
    Q_INVOKABLE void storeShot(const QString& id, const QString& title, const QString& prompt,
                               int seconds, const QString& scene = {});
    Q_INVOKABLE void archive(const QString& id);
    Q_INVOKABLE void moveShot(const QString& id, int delta);
    Q_INVOKABLE QString imagePrompt(const QString& asset, const QString& view) const;
    Q_INVOKABLE void planImage(const QString& asset, const QString& view, const QString& route);
    Q_INVOKABLE void planMotion(const QString& shot, const QString& route, const QString& style,
                                int seed, bool sound);
    Q_INVOKABLE void planSound(const QString& type, const QString& text, int duration,
                               const QString& route, int seed);
    Q_INVOKABLE QVariantList extensionModels(int target, const QString& clipId = {},
                                             bool atStart = false) const;
    Q_INVOKABLE QVariantMap preferredExtensionModel(const QString& clipId, int target,
                                                    bool atStart = false) const;
    Q_INVOKABLE QVariantMap estimateExtension(const QString& routeId, const QString& clipId,
                                              int seconds, bool sound = false) const;
    Q_INVOKABLE void planClipExtension(const QString& clipId, int target, bool atStart, int seconds,
                                       const QString& routeId, const QString& prompt,
                                       bool nativeAudio = false, bool emptyOpening = false);
    // Change a finished shot in place.
    Q_INVOKABLE QVariantList editModels() const;
    Q_INVOKABLE QVariantMap estimateShotEdit(const QString& clipId, int first, int end,
                                             const QString& model) const;
    // Direction is what the filmmaker typed. Detail is what an assistant or the story adds to it.
    Q_INVOKABLE void planShotEdit(const QString& clipId, int first, int end, const QString& model,
                                  const QString& direction, const QString& detail = {});
    Q_INVOKABLE void askAboutShot(const QString& clipId, const QString& text,
                                  const QVariantList& suspects);
    Q_INVOKABLE QVariantList shotEdits(const QString& clipId) const;
    // Make a shot again, for motion no repair can hide. A take starts on the old first frame, or opens
    // anew and only matches its look.
    Q_INVOKABLE QVariantList remakeModels(bool newOpening = false) const;
    Q_INVOKABLE QString preferredRemake(const QString& clipId, bool newOpening = false) const;
    Q_INVOKABLE bool changesOpening(const QString& direction) const;
    Q_INVOKABLE QString shotStory(const QString& clipId) const;
    Q_INVOKABLE QVariantMap estimateRemake(const QString& clipId, const QString& model) const;
    Q_INVOKABLE void planRemake(const QString& clipId, const QString& model, const QString& direction,
                                const QString& story);
    // Tweak a finished take before it goes into the cut. The result is another take of the same shot.
    // Ways: "edit" changes this take, "look" makes a new one that keeps its place and characters, and
    // "fresh" makes one from words and the references of the shot.
    Q_INVOKABLE QVariantList tweakModels(const QString& takeId, const QString& way) const;
    Q_INVOKABLE QString preferredTweak(const QString& takeId, const QString& way) const;
    Q_INVOKABLE QVariantMap estimateTweak(const QString& takeId, const QString& way,
                                          const QString& model) const;
    Q_INVOKABLE QString takeStory(const QString& takeId) const;
    Q_INVOKABLE void tweakTake(const QString& takeId, const QString& way, const QString& direction,
                               const QString& detail, const QString& model);
    Q_INVOKABLE void askAboutTake(const QString& takeId, const QString& text);
    // Shape a take before the edit: trim, speed, framing, color and volume. The open take plays as it
    // will look in the cut. Each change shows at once and is saved with the project.
    QVariantMap shaping() const;
    Transport* shapePlayer() const { return shaped ? shaped->player.get() : nullptr; }
    creative::Shape takeShape(const QString& takeId) const;
    Q_INVOKABLE void openShape(const QString& takeId);
    Q_INVOKABLE void closeShape();
    Q_INVOKABLE void setShape(const QVariantMap& values, bool save = true);
    Q_INVOKABLE void peekShape(int sourceFrame);
    Q_INVOKABLE QImage shapeTile(double place) const; // From 0 at the start of the take to 1.
    Q_INVOKABLE void sendToEdit(const QString& takeId, const QString& shot);
    // What to say when a model and a shot's pictures don't suit each other, with the closest model that
    // takes them. Empty when they do. This is advice: only the filmmaker changes the model.
    Q_INVOKABLE QVariantMap modelAdvice(const QString& current, const QString& prompt,
                                        int seconds) const;
    // Thumbnails for the finished movie.
    QVariantList covers() const;
    int coverJobs() const;
    Q_INVOKABLE QVariantList coverModels(bool guided) const;
    Q_INVOKABLE void prepareStills(const QUrl& movie);
    void stopStills() { stillsWork.cancel(); }
    Q_INVOKABLE void makeCovers(const QString& direction, const QString& look, const QString& side,
                                const QString& model, int count, const QUrl& frame = {});
    Q_INVOKABLE void removeCover(const QString& id);
    Q_INVOKABLE QUrl previewCover(const QUrl& picture, const QString& headline, const QString& side);
    Q_INVOKABLE QUrl saveCover(const QUrl& movie, const QUrl& picture, const QString& headline,
                               const QString& side);
    Q_INVOKABLE QUrl savedCover(const QUrl& movie) const;
    struct ShotEdit {
        QString clip, sequence, source;
        Span edited;         // Source frames.
        bool remake = false; // The whole shot, made again.
    };
    const creative::Take* findTake(const QString& id) const;
    std::optional<ShotEdit> shotEdit(const QString& takeId) const;
    static std::optional<ShotEdit> shotTarget(const providers::Request& request);
    QString takeFile(const QString& takeId) const;
    QString takeRoute(const QString& takeId) const;
    void rememberClipRoute(const QString& sourceId, const QString& routeId);
    Q_INVOKABLE QVariantList choices(const QString& task, const QString& shot = {}) const;
    Q_INVOKABLE void approveReview();
    Q_INVOKABLE void discardReview();
    Q_INVOKABLE void cancelJob(const QString& id);
    void resumeVideoReceipt(const QString& receipt);
    Q_INVOKABLE void resumeJob(const QString& id);
    Q_INVOKABLE void importTake(const QString& shot, const QUrl& location);
    Q_INVOKABLE void previewReplacement(const QString& source, int first, bool closeGap);
    Q_INVOKABLE void keep(const QString& take, const QString& forShot);
    Q_INVOKABLE void insert(const QString& take, const QString& mode, int length = 0);
    Q_INVOKABLE void compare(const QString& a, const QString& b);
    Q_INVOKABLE void seek(int position);
    Q_INVOKABLE void toggleCompare();
    Q_INVOKABLE void stopComparison();
  signals:
    void motionPreviewReady(int frame, QImage image);
    void motionPreviewFailed(QString message);
    void motionHistoryChanged();
    void motionRestored(QVariantMap design);
    void motionProposed(QVariantList beats);
    void motionSaved();
    void planningChanged();
    void browseModels(QString task);
    void showGenerationJob(QString id);
    void falPrepared(QString endpoint, QString input, QStringList fields, QStringList required);
    void falPage(QString category, QVariantList models, QString nextCursor);
    void updated();
    void scoreChanged();
    void scoringChanged();
    void narrationChanged();
    void suggestionChanged();
    void writingReviewChanged();
    void connectionChecked(QString provider, QString name);
    void connectionSaved(QString provider, QString name);
    void changeChanged();
    void assemblyChanged();
    void showRoom(QString name);
    void scriptAccepted(QString text);
    void promptAccepted(QString kind, QString text);
    void connectionsChanged();
    void jobsChanged();
    void clipWorkChanged();
    void reviewChanged();
    void comparisonChanged();
    void framesChanged();
    void shapingChanged();
    void shapePlayerChanged();
    void focusAsset(QString id);
    void focusShot(QString id);
    void takeReady(QString id);
    void extensionReady(QVariantMap info);
    void shotEditReady(QVariantMap info);
    void stillsReady(QUrl movie, QVariantList frames, QString issue);
    void shotAdvised(QVariantMap advice);
    void takeAdvised(QVariantMap advice);
    void inserted();

  private:
    creative::Clearing clearing; // Saved with the project.
    QString placedScore;
    bool scoreArrived = false;
    int scoreUnderway() const;
    const providers::Job* orderedScore() const;
    const creative::Take* waitingScore() const;
    static providers::Request scoreRequest(const QString& performer, const creative::Score&, const Sequence& cut, bool clear);
    std::function<void()> putIn(Workspace&, const media::Engine&, const ProjectView&, const creative::Score&, const QByteArray& pcm,
                                const std::vector<std::pair<double, double>>& lines, Cleared, const media::Work&, const QString& order = {});
    void settleScore();
    // What an order costs on top of everything else in this project, and what stands in its way.
    QVariantMap orderTerms(const providers::Route&, providers::Money total, QString issue, bool sends = true) const;
    creative::Narration narrator; // Saved with the project.
    struct HeardLines {
        Id cut;
        Revision revision;
        std::vector<creative::Line> lines;
        std::vector<double> pitch;
        std::vector<int> voice; // Zero is the main narrator.
        double narratorPitch = 0;
    };
    std::optional<HeardLines> heardLines;
    struct NarrationOrder {
        creative::Narration next;
        std::vector<size_t> missing, ready;
        bool sample = false; // The narrator's voice still has to be learned.
    };
    bool voiceArrived = false;
    creative::Listener listener() const;
    NarrationOrder orderFor(const QVariantList& rows, const QVariantMap& voice) const;
    providers::Request lineRequest(const creative::Narration&, size_t line) const;
    const creative::Take* readingOf(const creative::Line&, const QString& route, const QString& voice) const;
    int voicesUnderway() const;
    void settleNarration();
    void placeNarration();
    QJsonArray motionDrafts;
    QVariantMap loadMotion(const QString& text, const QString& name, int seconds, int seed,
                           const QByteArray& json, const creative::References& previous, bool recover);
    struct MotionReview {
        QString token, service, binding, material;
    };
    std::optional<MotionReview> motionReview;
    creative::References motionPins;
    QList<QImage> motionPhotos;
    struct FrameRequest {
        QString json;
        int frame, seconds, seed;
    };
    std::optional<FrameRequest> motionNext;
    bool motionPainting = false;
    quint64 motionSession = 0;
    void paintMotion();
    QTemporaryDir stills;
    media::Work stillsWork;
    int stillSet = 0;
    QString shownCover;
    QMap<QString, QString> livePreferences;
    QMap<QString, QString> falInputs;
    QMap<QString, QString> falEndpoints;
    QString preparedEndpoint;
    QStringList requiredFields;
    QVariantList modelCatalog(providers::Task task) const;
    QVariantMap modelRow(const providers::Route& route) const;
    Span editSpan(const Clip& clip, int first, int end, const providers::Route& route) const;
    QList<creative::Take> shotTakes(const Clip& clip) const;
    QStringList shotPrompts(const Clip& clip) const;
    static int coveringSeconds(const providers::Route& route, int needed);
    int remakeSeconds(const Clip& clip, const providers::Route& route) const;
    int takeSeconds(const creative::Take& take) const;
    const providers::Route* closest(const QString& current, const QList<const providers::Route*>& usable) const;
    using OpenFootage = std::function<std::pair<media::PreviewPtr, Span>(Workspace&, const media::Work&)>;
    void consult(creative::ShotQuestion question, OpenFootage open,
                 std::function<void(const creative::ShotAdvice&)> answer);
    bool mayConsult(const QString& wanted);
    QVariantMap shotEditInfo(const creative::Take& take) const;
    using Mutation = std::function<void(creative::Book&, Project&)>;
    void mutate(Mutation, std::function<void()> after = {});
    void showRequest(providers::Request request);
    providers::Request imageRequest(const creative::Asset& asset, const QString& view,
                                    const QString& model) const;
    QStringList videoTargets(const QString& shot) const;
    struct VideoReview {
        QString token;
        creative::Book next;
        QList<providers::Request> requests;
        bool draft;
    };
    std::optional<VideoReview> matches;
    void enqueue(creative::Book next, QList<providers::Request> requests, bool saveBook,
                 std::function<void()> after = {});
    void dispatch();
    void endTask(const QString& id, bool stopWaiting = false);
    void resetTasks();
    bool permitted(const providers::Job& job) const;
    bool imagePending(const QString& id, const QString& view = {}) const;
    void revokeUnsent();
    void pauseOffline();
    QSet<QString> withdrawn;
    void cancelRequests(const QStringList& ids);
    void finishCancellation(const QString& id);
    QStringList readyRequests() const;
    void holdTake(const QString& take);
    void submitDraft(const creative::Suggestion& draft, const QString& model);
    QStringList batchIds;
    QHash<QString, QStringList> groups;
    struct ClipExtension {
        QString clipId, sequenceId;
        int target = 2;
        bool atStart = false;
        int requestedFrames = 0;
    };
    std::optional<ClipExtension> pendingExtension;
    QHash<QString, ClipExtension> clipExtensions;
    QHash<QString, QString> clipOriginRoutes;
    bool assetsSkipped = false;
    void start(const QString& id);
    void finishLocal(const QString& id, providers::Result result, const QString& error);
    void complete(providers::Jobs jobs, creative::Book book, const QString& id);
    void changeJobs(std::function<void(providers::Jobs&)> edit, std::function<void()> after = {});
    void idle(quint64 epoch, std::function<void()> action);
    QVariantList describeRefs(const creative::References& refs) const;
    QUrl image(const QString& digest) const;
    bool kept(const QString& id) const;
    enum class Step { Submit, Inspect, Download, Cancel };
    QString budgetKey() const;
    providers::Money limit() const;
    QString conflict(const providers::Request& req) const;
    void bindAccount(providers::Request& req) const;
    void nextRemote(const QString& id, Step step, const QUrl& download = {});
    void response(const QString& id, Step step, const providers::Update& reply,
                  providers::Result result);
    void schedule(const QString& id, int seconds = 1);
    void jobWriteFailed();
    struct DraftRequest {
        QString kind, text, service, model;
        QString binding = {};
        creative::ShotBrief brief = {};
        int seconds = 0;
        bool customPlan = false;
        // For an edit: the words as typed, and the cut they are about.
        QString request = {};
        std::shared_ptr<const creative::EditCut> cut = {};
    };
    void submitDraftRequest(DraftRequest request);
    void askForEdit(const QString& text, const QString& service, const QString& model);
    QList<int> shotLengths(const QString& model, int seconds = 0) const;
    void retimeDraft();
    QSet<int> directed;
    QList<creative::ShotVersion> storyBeats;
    QString shotIssue;
    bool draftDurationMismatch = false;
    bool draftStartFrameWarning = false;
    void makeDraft(const DraftRequest&, std::optional<creative::Suggestion> pasted = {});
    std::optional<DraftRequest> draftRequest;
    QVariantMap savedPlan(const QString& id) const;
    bool available(const providers::Route& route) const;
    QString bestVideo() const;
    void useBestVideo(bool first);
    void restoreLiveModels();
    providers::Request shotRequest(const creative::Book& from, const creative::Shot& card,
                                   const QString& model, int seed) const;
    void connectionsUpdated();
    std::optional<creative::Suggestion> writing;
    std::optional<creative::Assembly> plan;
    std::optional<creative::Proposal> proposal;
    QString passage, intent;
    double adjustment = 0;
    Revision scriptBase = 0;
    QString draftStory;
    int passageSeconds = 0;
    Id proposalTarget;
    Studio& editor;
    std::shared_ptr<providers::Runtime> runtime;
    providers::Connections connections;
    struct Running {
        media::Work work;
        providers::Gate maySubmit = std::make_shared<std::atomic_bool>(true);
        int percent = 0, backoff = 0, retries = 0;
        quint64 timer = 0;
        QString proposedReceipt;
        bool inFlight = false, cancelSent = false;
    };
    QMap<QString, Running> running;
    quint64 nextTimer = 0;
    QString folder;
    creative::Book book;
    providers::Jobs queue;
    std::optional<providers::Request> pending;
    QString seal;
    quint64 generation = 0;
    QThreadPool producers;
    std::unique_ptr<Transport> firstPlayer, secondPlayer;
    struct ShapedTake {
        QString id;
        media::Asset asset;
        creative::Shape shape;
        QByteArray pcm;
        std::string sound; // What the mixed sound was made for.
        std::unique_ptr<Transport> player;
        int first = 0, length = 0; // The part in use, in frames of the retimed clip.
    };
    std::unique_ptr<ShapedTake> shaped;
    QMap<QString, creative::Shape> unsavedShapes; // Waiting for the project to be free.
    Rate shapeRate() const;
    void leaveShape();
    void showShape(int position);
    void saveShapes();
    void keepThen(const QString& take, const QString& shot, std::function<void()> after);
    bool audioOnly = false;
    int span = 0;
    Rate leftRate, rightRate;
};
// A timeline frame at a size image-to-video models accept, and a free name to keep it under.
QImage fitEdgeFrame(QImage frame);
QString uniqueAssetName(const creative::Book& book, const QString& base);
} // namespace aureon::desktop

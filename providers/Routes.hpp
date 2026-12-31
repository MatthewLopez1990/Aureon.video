#pragma once
#include "creative/Book.hpp"
#include <QJsonObject>

namespace aureon::providers {
using Money = qint64; // USD millionths. Negative quotes mean no published, usable estimate.
// These numbers persist in account settings and approval bindings.
enum class Service {
    Local = 0,
    Fal = 1,
    Higgsfield = 2,
    Ollama = 3,
    Runway = 4,
    Replicate = 5,
    Luma = 6,
    Grok = 7,
    WaveSpeed = 8,
    ChatGPT = 9
};
struct VideoService {
    Service service;
    QString id, name, origin, portal, instructions;
    bool canCancel;
    int pollSeconds;
};
const QList<VideoService>& videoServices();
const VideoService* videoService(Service);
enum class Task { Motion, Image, Sound, Text, Voice, Score };
enum class ReferenceMode { None, StartFrame, References, VideoContinue, VideoEdit };
struct Route {
    QString id, name, endpoint;
    Service service;
    Task task;
    int minRefs, maxRefs, minSeconds, maxSeconds;
    Money unitCost;
    QString unit, format;
    int lengthStep = 1;
    Money audioExtra = -1;
    int maximumPrompt = 3500;
    QString apiModel = {};
    ReferenceMode referenceMode = ReferenceMode::None;
    QStringList aspectRatios = {"16:9", "21:9", "4:3", "1:1", "9:16"};
    QString priceDate = {};
    int durationStep() const { return lengthStep; }
    bool audioToggle() const { return audioExtra >= 0; }
    int promptLimit() const { return maximumPrompt; }
    bool subscription() const { return service == Service::ChatGPT; }
    bool api() const { return videoService(service) != nullptr; }
    bool remote() const { return api() || subscription(); }
    // Makes video from a description alone and has no input for pictures.
    bool wordsOnly() const {
        return remote() && task == Task::Motion && referenceMode == ReferenceMode::None && !maxRefs;
    }
    bool canCancel() const { return !api() || videoService(service)->canCancel; }
};
// Models that say one line of narration.
const QList<Route>& voiceCatalog();
bool saysLines(const QString& route);
// Models that play one piece of music for a whole film, from a description of every part.
const QList<Route>& scoreCatalog();
bool playsScores(const QString& route);
// Goes straight into the film. It is not a shot that waits to be chosen.
bool forFilm(const QString& route);
struct ReadyVoice {
    QString name, about;
};
const QList<ReadyVoice>& readyVoices();
// Pictures belong to a view of an asset. A thumbnail has this view and no asset.
inline const QString coverView = QStringLiteral("Thumbnail");
struct Request {
    QString route, account, binding;
    QString prompt, title, shot, asset, view, style, model;
    int revision = 0, seconds = 0, seed = 0;
    bool nativeAudio = false;
    creative::References references;
    QString aspectRatio = {};
    bool cover() const { return asset.isEmpty() && view == coverView; }
    bool picture() const { return !asset.isEmpty() || cover(); }
    bool voice() const { return saysLines(route); }
    bool score() const { return playsScores(route); }
    bool forFilm() const { return providers::forFilm(route); }
    QString effectiveAspectRatio() const {
        return aspectRatio.isEmpty() ? QStringLiteral("16:9") : aspectRatio;
    }
};
// The take a request changes, if it changes one. Saved with the request.
QString baseTake(const Request&);
const QList<Route>& catalog();
const QList<Route>& continuationCatalog();
// Models that change a finished shot, and picture models that redraw a film frame.
const QList<Route>& editCatalog();
const QList<Route>& coverCatalog();
bool offered(const QString& id);
const Route& route(const QString& id);
QString serviceName(Service);
int falElo(const QString& endpoint);
int modelElo(const Route&);
QString explain(const Request&);
bool validDuration(const Route& route, int seconds);
Money quote(const Request&);
QString amount(Money);
QString digest(const Request&);
QJsonObject description(const Request&);
Request parseRequest(const QJsonObject&, bool historical = false);
QJsonObject termsFor(const Request&);
QString approvalDigest(const Request&, const QJsonObject& terms, Money estimate);
QString legacyDigest(const Request&, Money estimate);
Request motion(const creative::Shot&, const QString& route, int seed, const QString& aspectRatio = {});
Request audio(const QString& sound, const QString& description, int seconds, const QString& route,
              int seed);
QString expand(const QString& prompt, const creative::Book& book, const creative::References& references,
               const Route& model);
QString expand(const QString& prompt, const creative::Book& book,
               const creative::References& references, ReferenceMode mode = ReferenceMode::StartFrame,
               int maxChars = 0);
} // namespace aureon::providers

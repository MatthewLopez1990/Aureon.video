#pragma once
#include "Shape.hpp"
#include "storage/Project.hpp"
#include <QImage>
#include <QJsonArray>
#include <QMap>
#include <QStringList>

namespace aureon::creative {
inline constexpr auto mentionPattern = R"((?<![\w@])@([A-Za-z_][A-Za-z0-9_]*)(?:\.([A-Za-z]+))?)";
struct AspectSpec {
    QString id;
    QString label;
    QSize frame720;
    QString fluxSize;
    QString runwayRatio;
    QString waveSpeed;
};
const QList<AspectSpec>& aspectRatios();
bool validAspectRatio(const QString& ratio);
QString normalizeAspectRatio(const QString& ratio);
const AspectSpec& aspectSpec(const QString& ratio);
QString fresh();
QStringList viewsFor(const QString& kind);
QString storeReference(const QString& project, const QImage& image);
QImage loadPicture(const QString& localFile);
QString referencePath(const QString& folder, const QString& hash);
QString takePath(const QString& folder, const QString& hash, const QString& suffix);
bool validDigest(const QString&);
struct View {
    QString id, view, digest, origin;
    int number = 0;
    bool approved = false, removed = false;
};
struct Asset {
    QString id, kind, name, alias, notes;
    QList<View> versions;
    QMap<QString, QString> directions = {};
    const View* latest(const QString& view, bool approvedOnly = true) const;
    QStringList views() const;
    bool omitted(const QString& view) const;
};
QStringList requestedViews(const QString& kind, const QString& notes);
QString referenceTraits(QString notes);
// Up to `limit` characters, ending at a sentence if one fits or else at a word.
QString shortened(const QString& text, int limit);
QString referencePrompt(const Asset& asset, const QString& view, const QString& aspectRatio = {});
struct Reference {
    QString asset, version, view, digest;
    bool operator==(const Reference&) const = default;
};
using References = QList<Reference>;
QJsonArray pins(const References& refs);
References readPins(const QJsonArray& list);
struct ShotVersion {
    QString title, prompt;
    int seconds = 5;
    References references;
    QString scene = {};
    bool operator==(const ShotVersion&) const = default;
};
struct Shot {
    QString id;
    QList<ShotVersion> history;
    QString choice;
    bool archived = false;
    const ShotVersion& current() const { return history.last(); }
    int number() const { return int(history.size()); }
};
struct Take {
    QString id, operation, shot, route, label, prompt, digest, suffix, poster;
    int revision = 0, index = 0, frames = 0;
    References references;
    bool late = false, sound = false, cancelled = false, sample = false, removed = false;
    QString base = {}; // The take this one was made from. Its pictures may differ from the shot's.
    Shape shape = {};  // How it goes into the cut.
};
// A thumbnail made for the finished film.
struct Cover {
    QString id, digest, prompt, origin;
};
// How every shot of the film should look and sound. Each shot is made on its own, so it is told again.
struct SharedDirection {
    QString look, narrator;
    bool music = false; // Shots may bring their own music. Otherwise the film is scored as a whole.
    bool operator==(const SharedDirection&) const = default;
};
struct Book {
    Revision versionStamp = 0;
    QList<Asset> assets;
    QList<Shot> shots;
    QList<Take> takes;
    QStringList scripts;
    QList<Cover> covers;
    QString aspectRatio = "16:9";
    SharedDirection shared = {};
    bool drafting = false; // The newest script came from typing, so more typing can replace it.

    static Book open(const Project& project);
    static Book parse(const QByteArray& bytes);
    QByteArray encode() const;
    Document document() const;
    void store(Project& project);
    void setAspectRatio(const QString& ratio);
    void share(SharedDirection direction);
    // Saves a version on purpose. `draft` saves typing without filling History with every pause.
    void script(const QString& text);
    void draft(const QString& text);
    void trimHistory();
    QString scriptText() const { return scripts.isEmpty() ? QString() : scripts.last(); }
    QString addAsset(const QString& kind, const QString& title, const QString& notes);
    void describeAsset(const QString& id, const QString& name, const QString& notes);
    QString offer(const QString& asset, const QString& view, const QString& digest,
                  const QString& origin);
    void directView(const QString& asset, const QString& view, const QString& details);
    void approve(const QString& viewId);
    void removeView(const QString& viewId);
    bool hasPictures() const;
    const Asset& asset(const QString& id) const;
    const View& version(const QString& viewId) const;
    References resolve(const QString& text) const;
    QString saveShot(QString shotId, const QString& name, const QString& prompt, int seconds,
                     const QString& scene = {});
    const Shot& shot(const QString& id) const;
    const Take& take(const QString& id) const;
    void reorder(const QString& id, int delta);
    void archive(const QString& id);
    void restoreShot(const QString& id, int version);
    bool outdated(const Shot& shot) const;
    bool attach(Take take);
    void choose(const QString& shotId, const QString& takeId);
    void shape(const QString& takeId, const Shape& shape);
    void removeTake(const QString& id);
    void addCover(Cover cover);
    void removeCover(const QString& id);
    void validate() const;
};
} // namespace aureon::creative

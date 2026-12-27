#pragma once
#include "media/Engine.hpp"
#include <QLockFile>
#include <QString>
#include <memory>
#include <optional>

// Put a new version of this app in place without asking anyone to drag files. A checked copy waits
// beside the user's settings until the app quits, then the two versions trade places in one step.
namespace aureon::desktop {
struct Release {
    QString version, file, sha256;
    qint64 bytes = 0;
    bool downloadable() const { return !file.isEmpty() && !sha256.isEmpty() && bytes > 0; }
};
// Reads GitHub's answer. Drafts, prereleases and odd version names give an empty version.
Release readRelease(const QByteArray& json);
bool newerVersion(const QString& candidate, const QString& current);

// macOS slows apps down once their windows are covered or closed. Hold this while someone waits.
std::shared_ptr<void> fullSpeed(const QString& reason);

// What a bundle must prove before it may replace the installed one.
struct AppPolicy {
    QString requirement; // For codesign.
    bool notarized = true;
};
AppPolicy releasePolicy();

class SelfUpdate {
  public:
    SelfUpdate(QString app, QString folder, AppPolicy policy);
    // Nothing when this copy runs from a disk image, a build folder or a place that cannot change.
    static std::optional<SelfUpdate> forThisApp();
    static QString versionOf(const QString& app);

    // The installed copy is one this updater may replace.
    bool supported() const;
    QString downloads() const { return folder + "/download"; }
    // One window at a time gets, checks or clears an update. Null while another one does.
    std::unique_ptr<QLockFile> claim() const;
    // Check a downloaded disk image and leave its app ready. Throws with a reason people can read.
    void prepare(const QString& image, const Release& release, const media::Work& work = {}) const;
    QString readyVersion() const; // Empty when nothing newer waits.
    // Trade places with the waiting version. False when there is none, or another copy is open.
    bool install() const;
    void clean() const; // Remove what an earlier update left.
    void reopen(const QString& project) const;

  private:
    QString waiting() const { return folder + "/ready/" + name(); }
    QString name() const;
    void verify(const QString& bundle, const media::Work& work) const;
    bool openElsewhere() const;
    QString app, folder;
    AppPolicy policy;
};
} // namespace aureon::desktop

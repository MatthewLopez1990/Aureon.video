#include "SelfUpdate.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QVersionNumber>
#ifdef Q_OS_MACOS
#include <cstdio>
#include <libproc.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace aureon::desktop {
using media::ensure;
using media::Work;

Release readRelease(const QByteArray& json) {
    static const QRegularExpression tag(R"(\Av([0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6})\z)"),
        digest(R"(\Asha256:([0-9a-f]{64})\z)");
    const auto record = QJsonDocument::fromJson(json).object();
    if (record["draft"] != QJsonValue(false) || record["prerelease"] != QJsonValue(false))
        return {};
    Release release{tag.match(record["tag_name"].toString()).captured(1), {}, {}, 0};
    const auto wanted = "Aureon.video-" + release.version + "-macOS-universal.dmg";
    for (const auto& value : record["assets"].toArray()) {
        const auto asset = value.toObject();
        if (release.version.isEmpty() || asset["name"] != wanted)
            continue;
        release.file = wanted;
        release.sha256 = digest.match(asset["digest"].toString()).captured(1);
        release.bytes = asset["size"].toInteger();
    }
    return release;
}
bool newerVersion(const QString& candidate, const QString& current) {
    const auto next = QVersionNumber::fromString(candidate), now = QVersionNumber::fromString(current);
    return !next.isNull() && !now.isNull() && next > now;
}
AppPolicy releasePolicy() {
    return {"=anchor apple generic and identifier \"video.aureon.editor\" and "
            "certificate 1[field.1.2.840.113635.100.6.2.6] exists and "
            "certificate leaf[field.1.2.840.113635.100.6.1.13] exists and "
            "certificate leaf[subject.OU] = \"4L9Y3U57M3\"",
            true};
}

SelfUpdate::SelfUpdate(QString installed, QString waitingFolder, AppPolicy rules)
    : app(std::move(installed)), folder(std::move(waitingFolder)), policy(std::move(rules)) {
}
QString SelfUpdate::name() const {
    return QFileInfo(app).fileName();
}
std::unique_ptr<QLockFile> SelfUpdate::claim() const {
    auto lock = std::make_unique<QLockFile>(folder + "/update.lock");
    lock->setStaleLockTime(0); // Held for as long as its process lives.
    return lock->tryLock() ? std::move(lock) : nullptr;
}
QString SelfUpdate::versionOf(const QString& bundle) {
#ifdef Q_OS_MACOS
    const auto plist = bundle + "/Contents/Info.plist";
    return QFileInfo::exists(plist)
               ? QSettings(plist, QSettings::NativeFormat).value("CFBundleShortVersionString").toString()
               : QString();
#else
    Q_UNUSED(bundle);
    return {};
#endif
}

#ifdef Q_OS_MACOS
namespace {
// Run one of the Mac's own tools. Stops it when the app is asked to quit.
bool run(const QString& tool, const QStringList& arguments, const Work& work, int seconds = 180) {
    QProcess process;
    process.setProgram(tool);
    process.setArguments(arguments);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start();
    for (int waited = 0; !process.waitForFinished(100); ++waited) {
        if (process.state() == QProcess::NotRunning)
            return false;
        if (work.cancelled->load() || waited > seconds * 10) {
            process.kill();
            process.waitForFinished(2000);
            work.check();
            return false;
        }
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
// A disk image that is always put away again, even when a check fails.
class Disk {
  public:
    Disk(const QString& image, const Work& work) {
        ensure(point.isValid(), "There is no room to open the update.");
        ensure(run("/usr/bin/hdiutil",
                   {"attach", "-readonly", "-nobrowse", "-noautoopen", "-noverify", "-mountpoint",
                    point.path(), image},
                   work),
               "The downloaded update could not be opened.");
        open = true;
    }
    ~Disk() {
        if (open && !run("/usr/bin/hdiutil", {"detach", point.path()}, {}, 60))
            run("/usr/bin/hdiutil", {"detach", "-force", point.path()}, {}, 20);
        // Only the empty mount folder is removed, never what is inside a disk still attached.
        point.setAutoRemove(false);
        QDir().rmdir(point.path());
    }
    Disk(const Disk&) = delete;
    Disk& operator=(const Disk&) = delete;
    QString path() const { return point.path(); }

  private:
    QTemporaryDir point;
    bool open = false;
};
bool sameVolume(const QString& a, const QString& b) {
    struct stat first{}, second{};
    return !stat(QFile::encodeName(a), &first) && !stat(QFile::encodeName(b), &second) &&
           first.st_dev == second.st_dev;
}
void remove(const QString& path) {
    if (QFileInfo::exists(path))
        QDir(path).removeRecursively();
}
} // namespace

std::optional<SelfUpdate> SelfUpdate::forThisApp() {
    const auto app = QDir(QCoreApplication::applicationDirPath() + "/../..").canonicalPath();
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Update";
    if (!app.endsWith(".app") || app.contains("/AppTranslocation/") || app.startsWith("/Volumes/") ||
        !QFileInfo(QFileInfo(app).path()).isWritable() || !QDir().mkpath(folder) || !sameVolume(app, folder))
        return {};
    return SelfUpdate(app, folder, releasePolicy());
}
bool SelfUpdate::supported() const {
    return run("/usr/bin/codesign", {"--verify", "-R", policy.requirement, app}, {}, 30);
}
void SelfUpdate::verify(const QString& bundle, const Work& work) const {
    const QFileInfo info(bundle);
    ensure(info.isDir() && !info.isSymLink() &&
               run("/usr/bin/codesign",
                   {"--verify", "--deep", "--strict", "--all-architectures", "-R", policy.requirement, bundle},
                   work),
           "The update is not signed by the maker of this app, so it was not installed.");
    ensure(!policy.notarized || run("/usr/sbin/spctl", {"--assess", "--type", "execute", bundle}, work),
           "Apple has not approved this update, so it was not installed.");
}
void SelfUpdate::prepare(const QString& image, const Release& release, const Work& work) const {
    ensure(newerVersion(release.version, versionOf(app)), "This version is already installed.");
    ensure(QString::fromStdString(media::hashFile(image, work)) == release.sha256,
           "The download was incomplete or changed on the way. It will be tried again later.");
    ensure(QDir().mkpath(folder), "The update has nowhere to wait.");
    QTemporaryDir stage(folder + "/checking-XXXXXX");
    ensure(stage.isValid(), "The update has nowhere to wait.");
    const auto copy = stage.filePath(name());
    {
        const Disk disk(image, work);
        const auto found = disk.path() + "/" + name();
        ensure(QFileInfo(found).isDir() && !QFileInfo(found).isSymLink() &&
                   run("/usr/bin/ditto", {found, copy}, work),
               "The update could not be copied. Check that there is free space.");
    }
    verify(copy, work);
    ensure(versionOf(copy) == release.version, "The download holds a different version than expected.");
    work.check();
    remove(folder + "/ready");
    ensure(QDir().mkpath(folder + "/ready") && QDir().rename(copy, waiting()),
           "The update could not be saved.");
}
QString SelfUpdate::readyVersion() const {
    const auto version = versionOf(waiting());
    return newerVersion(version, versionOf(app)) ? version : QString();
}
bool SelfUpdate::openElsewhere() const {
    std::vector<pid_t> all(size_t(std::max(0, proc_listallpids(nullptr, 0)) + 256));
    all.resize(size_t(std::max(0, proc_listallpids(all.data(), int(all.size() * sizeof(pid_t))))));
    const auto inside = QFile::encodeName(QFileInfo(app).canonicalFilePath() + "/Contents/MacOS/" +
                                          QFileInfo(app).completeBaseName());
    return std::ranges::any_of(all, [&](pid_t id) {
        char path[PROC_PIDPATHINFO_MAXSIZE] = {};
        return id != getpid() && proc_pidpath(id, path, sizeof(path)) > 0 && inside == path;
    });
}
bool SelfUpdate::install() const {
    if (readyVersion().isEmpty() || !supported() || openElsewhere())
        return false;
    try {
        verify(waiting(), {});
    } catch (const std::exception&) {
        remove(folder + "/ready");
        return false;
    }
    // Both apps stay whole at every moment. Afterwards the earlier version waits in the folder.
    return !renamex_np(QFile::encodeName(waiting()), QFile::encodeName(app), RENAME_SWAP);
}
void SelfUpdate::clean() const {
    remove(folder + "/download");
    if (readyVersion().isEmpty())
        remove(folder + "/ready");
    for (const auto& left : QDir(folder).entryList({"checking-*"}, QDir::Dirs))
        remove(folder + "/" + left);
}
void SelfUpdate::reopen(const QString& project) const {
    QStringList arguments{"-n", app};
    if (!project.isEmpty())
        arguments << "--args" << project;
    QProcess::startDetached("/usr/bin/open", arguments);
}
#else
std::shared_ptr<void> fullSpeed(const QString&) {
    return {};
}
std::optional<SelfUpdate> SelfUpdate::forThisApp() {
    return {};
}
bool SelfUpdate::supported() const {
    return false;
}
void SelfUpdate::prepare(const QString&, const Release&, const Work&) const {
}
QString SelfUpdate::readyVersion() const {
    return {};
}
bool SelfUpdate::install() const {
    return false;
}
void SelfUpdate::clean() const {
}
void SelfUpdate::reopen(const QString&) const {
}
#endif
} // namespace aureon::desktop

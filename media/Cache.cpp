#include "Cache.hpp"
#include "Codec.hpp"
#include "StripCache.hpp"
#include <QDir>
#include <QRegularExpression>
#include <QUuid>

namespace aureon::media {
namespace {
// A unique lease permits several readers. A dead process's leases are reclaimed by QLockFile.
std::shared_ptr<QLockFile> tryHold(const QString& path, int timeout = 0) {
    auto lock = std::make_shared<QLockFile>(path);
    lock->setStaleLockTime(0);
    return lock->tryLock(timeout) ? lock : nullptr;
}

bool removeIfFree(const QString& folder) {
    const QFileInfo info(folder);
    if (!info.isDir() || info.isSymLink())
        return false;
    const QDir dir(folder);
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    static const QRegularExpression lease(R"(^reader-[a-f0-9]{32}\.lock$)");
    const QStringList generated{"pictures.mjpg", "sound.s16", "seek.idx", stripFile};
    for (const auto& entry : entries) {
        if (!entry.isFile() || entry.isSymLink())
            return false;
        if (generated.contains(entry.fileName()))
            continue;
        if (!lease.match(entry.fileName()).hasMatch() || !tryHold(entry.absoluteFilePath()))
            return false;
    }
    for (const auto& name : generated) {
        auto path = dir.filePath(name);
        if (QFileInfo::exists(path) && !QFile::remove(path))
            return false;
    }
    return QDir().rmdir(folder);
}
} // namespace

std::shared_ptr<QLockFile> cacheMaintenance(const QString& root) {
    return tryHold(QDir(root).filePath("maintenance.lock"), 1500);
}
std::shared_ptr<QLockFile> pinCache(const QString& folder) {
    auto guard = cacheMaintenance(QFileInfo(folder).absolutePath());
    ensure(bool(guard), "Another window is maintaining this cache. Try again.");
    const auto id = QUuid::createUuid().toString(QUuid::Id128);
    auto pin = tryHold(folder + "/reader-" + id + ".lock");
    ensure(bool(pin), "Cannot open the local preview cache.");
    return pin;
}
bool clearInactive(const QString& folder) {
    auto guard = cacheMaintenance(QFileInfo(folder).absolutePath());
    return guard && removeIfFree(folder);
}

namespace {
struct CacheEntries {
    QList<std::pair<QString, qint64>> files;
    qint64 bytes = 0;
};
CacheEntries indexCache(const QString& root) {
    CacheEntries result;
    if (root.isEmpty() || QFileInfo(root).isSymLink())
        return result;
    static const QRegularExpression cacheName("^v1-[a-f0-9]{64}$");
    const auto candidates =
        QDir(root).entryInfoList({"v1-*"}, QDir::Dirs | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
    for (const auto& item : candidates) {
        if (!cacheName.match(item.fileName()).hasMatch())
            continue;
        const auto folder = item.absoluteFilePath();
        const auto bytes =
            QFileInfo(folder + "/pictures.mjpg").size() + QFileInfo(folder + "/sound.s16").size() +
            QFileInfo(folder + "/seek.idx").size() + QFileInfo(QDir(folder).filePath(stripFile)).size();
        result.files.append({folder, bytes});
        result.bytes += bytes;
    }
    return result;
}
} // namespace
qint64 cachedBytes(const QString& root) {
    return indexCache(root).bytes;
}
void trimCache(const QString& root, qint64 limit) {
    if (root.isEmpty() || !QFileInfo(root).isDir() || QFileInfo(root).isSymLink())
        return;
    const auto guard = cacheMaintenance(root);
    if (!guard)
        return;
    auto [entries, usage] = indexCache(root);
    for (const auto& [folder, bytes] : entries) {
        if (usage <= limit)
            break;
        if (removeIfFree(folder))
            usage -= bytes;
    }
}
} // namespace aureon::media

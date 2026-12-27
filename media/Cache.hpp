#pragma once
#include <QLockFile>
#include <memory>

namespace aureon::media {
// Short operations that must not overlap deletion. Playback uses a separate per-source lease.
std::shared_ptr<QLockFile> cacheMaintenance(const QString& root);
std::shared_ptr<QLockFile> pinCache(const QString& folder);
bool clearInactive(const QString& folder);
qint64 cachedBytes(const QString& root);
void trimCache(const QString& root, qint64 limit);
} // namespace aureon::media

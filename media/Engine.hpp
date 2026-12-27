#pragma once
#include "core/project/ProjectView.hpp"
#include <QFile>
#include <QImage>
#include <QLockFile>
#include <QVector>
#include <atomic>
#include <functional>
#include <memory>
#include <stdexcept>

namespace aureon::media {
class SourceUnavailable : public std::runtime_error {
  public:
    SourceUnavailable(const Id& id, const std::string& message) : std::runtime_error(message), id(id) {}
    Id id;
};

struct Work {
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    std::function<void(int)> progress;
    void cancel() const { cancelled->store(true); }
    void check() const;
};

struct Info {
    Rate rate;
    int frames;
    int width;
    int height;
    bool hasAudio;
    bool variable;
    bool assumeColor;
    bool fullRange;
    int videoIndex;
    int audioIndex;
    QString videoStart;
    QString videoCodec;
    QString audioCodec;
    std::string streams;
    bool audioOnly = false;
    QString transfer = {}, timecode = {};
    QString inputMatrix = "bt709";
};

struct FrameStore {
    QFile file;
    const uchar* mapped = nullptr;
    qint64 mappedSize = 0;
    ~FrameStore() {
        if (mapped)
            file.unmap(const_cast<uchar*>(mapped));
    }
};

struct Preview {
    std::shared_ptr<QLockFile> lease;
    std::shared_ptr<FrameStore> store;
    QString pictures;
    QVector<qint64> offsets;
    std::shared_ptr<QFile> audioFile;
    QByteArray pcm;
    QVector<float> peaks;
    QVector<QImage> thumbnails;
    int virtualFrames = 0;
    std::function<QImage(int)> renderFrame;
    int frameCount() const { return virtualFrames ? virtualFrames : int(offsets.size()) - 1; }
    QImage frame(int sourceFrame) const;
};
using PreviewPtr = std::shared_ptr<const Preview>;
struct Asset {
    MediaFile file;
    PreviewPtr preview;
};
struct Render {
    QString project;
    MediaFile file;
    Plan plan;
    QString destination;
};
struct Receipt {
    Revision revision;
    int frames;
    Sample samples;
    QString destination;
};

// Synchronous worker interface. No user-provided executable, filter, device or network URL.
struct Timeline;
class Engine {
  public:
    explicit Engine(QString cacheRoot, qint64 budget = 4LL * 1024 * 1024 * 1024)
        : cache(std::move(cacheRoot)), cacheLimit(budget) {}
    Info inspect(const QString& path, const Work& work = {}, const MediaFile* known = nullptr) const;
    Asset ingest(const QString& project, const QString& path, Origin origin,
                 const std::string& requiredDigest = {}, const Work& work = {},
                 const MediaFile* known = nullptr) const;
    QString sourcePath(const QString& project, const MediaFile& file) const;
    PreviewPtr open(const QString& project, const MediaFile& file, const Work& work = {}) const;
    Receipt renderCut(const Timeline&, const QString& destination, const Work& work = {}) const;
    Receipt render(const Render& request, const Work& work = {}) const;

  private:
    QString cache;
    qint64 cacheLimit;
};
} // namespace aureon::media

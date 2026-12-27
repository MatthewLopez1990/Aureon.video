#include "Codec.hpp"
#include "storage/Project.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <filesystem>
#ifdef __APPLE__
#include <stdio.h>
#endif

namespace aureon::media {
namespace {
QString mediaFolder(const QString& project) {
    const auto base = QFileInfo(project).canonicalFilePath();
    const QFileInfo folder(base + "/Media");
    ensure(!base.isEmpty() && folder.isDir() && !folder.isSymLink(),
           "The project's Media folder is missing.");
    return folder.canonicalFilePath();
}
std::string copyAndHash(const QString& path, QFile* copy, const Work& work) {
    QFile file(path);
    ensure(file.open(QIODevice::ReadOnly), "The original could not be opened.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        work.check();
        const auto bytes = file.read(1024 * 1024);
        ensure(!bytes.isEmpty(), "An error occurred while reading the original.");
        hash.addData(bytes);
        if (copy)
            ensure(copy->write(bytes) == bytes.size(), "Could not copy media. Check free space.");
    }
    ensure(file.error() == QFileDevice::NoError, "Could not read the entire original.");
    return hash.result().toHex().toStdString();
}

QString storeCopy(const QString& project, const QString& path, const std::string& digest,
                  const Work& work) {
    const auto folder = mediaFolder(project);
    const auto name = QString::fromStdString(digest) + "." + QFileInfo(path).suffix().toLower();
    const auto target = folder + "/" + name;
    const auto relative = "Media/" + name;
    if (QFileInfo::exists(target)) {
        ensure(!QFileInfo(target).isSymLink() && hashFile(target, work) == digest,
               "A managed copy has changed. Link the original in place instead.");
        return relative;
    }
    checkSpace(folder, QFileInfo(path).size());
    QTemporaryFile stage(folder + "/Aureon-import-XXXXXX");
    ensure(stage.open(), "Cannot stage a copy in the project's Media folder.");
    ensure(copyAndHash(path, &stage, work) == digest && stage.flush(),
           "The original changed during import.");
    stage.close();
    work.check();
    publish(stage.fileName(), target);
    return relative;
}
} // namespace

void publish(const QString& staged, const QString& destination) {
    // Both names are on the same volume. Never replace a file, even if it appeared during the render.
#ifdef __APPLE__
    const bool success = renamex_np(QFile::encodeName(staged).constData(),
                                    QFile::encodeName(destination).constData(), RENAME_EXCL) == 0;
#else
    std::error_code error;
    std::filesystem::create_hard_link(QFileInfo(staged).filesystemFilePath(),
                                      QFileInfo(destination).filesystemFilePath(), error);
    const bool success = !error;
#endif
    ensure(success,
           "Could not publish the file. Check for an existing name and a writable local folder.");
}

std::string hashFile(const QString& path, const Work& work) {
    return copyAndHash(path, nullptr, work);
}
void verifySource(const MediaFile& file, const QString& path, const Work& work) {
    const QFileInfo input(path);
    if (!input.isFile() || !input.isReadable())
        throw SourceUnavailable(file.source.id, "Original missing or unreadable. Locate " + file.name +
                                                    " at " + path.toStdString());
    if (hashFile(path, work) != file.digest)
        throw SourceUnavailable(file.source.id,
                                "The original has changed. Locate the matching file for " + file.name +
                                    " at " + path.toStdString());
}

QString Engine::sourcePath(const QString& project, const MediaFile& file) const {
    validateFile(file);
    const auto locator = QString::fromStdString(file.locator);
    if (file.origin == Origin::Link)
        return locator;
    const auto relativeDir = QFileInfo(locator).path();
    const auto folder = relativeDir == "Takes" ? QFileInfo(project).canonicalFilePath() + "/Takes"
                                               : mediaFolder(project);
    ensure(!QFileInfo(folder).isSymLink(), "Unsafe media folder.");
    const auto path = folder + "/" + QFileInfo(locator).fileName();
    ensure(!QFileInfo(path).isSymLink(), "Managed media cannot point outside its project.");
    return path;
}

Asset Engine::ingest(const QString& project, const QString& path, Origin origin,
                     const std::string& requiredDigest, const Work& work, const MediaFile* known) const {
    work.check();
    const auto info = inspect(path, work, known);
    const auto digest = hashFile(path, work);
    ensure(requiredDigest.empty() || digest == requiredDigest,
           "Choose the same original. The file contents differ.");
    MediaFile record{{newId(), info.rate, info.frames, info.hasAudio, info.audioOnly},
                     digest,
                     QFileInfo(path).fileName().toStdString(),
                     QFileInfo(path).absoluteFilePath().toStdString(),
                     origin,
                     info.width,
                     info.height,
                     info.streams};
    // Confirm a complete, playable proxy before publishing a copy into managed storage.
    auto preview = preparePreview(cache, cacheLimit, path, info, record, work);
    if (origin == Origin::Link)
        verifySource(record, path, work);
    else
        record.locator = storeCopy(project, path, digest, work).toStdString();
    validateFile(record);
    return {record, preview};
}
PreviewPtr Engine::open(const QString& project, const MediaFile& file, const Work& work) const {
    const auto path = sourcePath(project, file);
    verifySource(file, path, work);
    const auto info = inspect(path, work, &file);
    ensure(info.frames == file.source.frames && info.rate == file.source.rate &&
               info.hasAudio == file.source.hasAudio && info.width == file.width &&
               info.height == file.height,
           "The source format no longer matches this project.");
    return preparePreview(cache, cacheLimit, path, info, file, work);
}
} // namespace aureon::media

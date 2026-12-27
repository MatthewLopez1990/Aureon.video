#include "Portable.hpp"
#include "Book.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

namespace aureon::creative {
namespace {
using media::ensure;
struct Dependency {
    QString source;
    QString target;
    std::string hash;
};
using Files = QList<Dependency>;
void addPicture(Files& files, const QString& root, const QString& out, const QString& hash) {
    if (!hash.isEmpty())
        files.append({referencePath(root, hash), referencePath(out, hash), hash.toStdString()});
}
// Locating a moved file adds a record beside the old one. Either can supply the same bytes.
QString original(const media::Engine& media, const QString& root, const Library& library,
                 const MediaFile& wanted) {
    const auto path = media.sourcePath(root, wanted);
    if (QFileInfo::exists(path))
        return path;
    for (const auto& [id, record] : library)
        if (record.digest == wanted.digest)
            if (const auto other = media.sourcePath(root, record); QFileInfo::exists(other))
                return other;
    return path;
}
Files dependencies(const QString& root, const Library& library, const Project& copy) {
    const auto view = copy.read();
    const auto book = Book::open(copy);
    const auto out = copy.folder();
    Files files;
    media::Engine media({});
    for (const auto& [id, record] : library) {
        const auto& replacement = view.library.at(id);
        if (replacement.origin == Origin::Link)
            continue; // Restore retains external links for Locate.
        files.append(
            {original(media, root, library, record), media.sourcePath(out, replacement), record.digest});
    }
    for (const auto& asset : book.assets)
        for (const auto& v : asset.versions)
            addPicture(files, root, out, v.digest);
    for (const auto& cover : book.covers)
        addPicture(files, root, out, cover.digest);
    for (const auto& take : book.takes) {
        addPicture(files, root, out, take.poster);
        const auto registered = library.find(take.id.toStdString());
        if (registered != library.end()) {
            ensure(registered->second.digest == take.digest.toStdString(),
                   "This take does not match its original.");
            continue;
        }
        files.append({takePath(root, take.digest, take.suffix), takePath(out, take.digest, take.suffix),
                      take.digest.toStdString()});
    }
    return files;
}
void copyChecked(const Dependency& item, const media::Work& work) {
    ensure(QFileInfo(item.source).isFile() && QFileInfo(item.source).isReadable() &&
               !QFileInfo(item.source).isSymLink(),
           "Locate the missing original before making a copy.\n" + item.source);
    ensure(media::hashFile(item.source, work) == item.hash,
           "An original has changed. Locate the matching file.\n" + item.source);
    if (!QFileInfo::exists(item.target)) {
        media::checkSpace(QFileInfo(item.target).absolutePath(), QFileInfo(item.source).size());
        QFile source(item.source), target(item.target);
        ensure(source.open(QIODevice::ReadOnly) &&
                   target.open(QIODevice::WriteOnly | QIODevice::NewOnly),
               "Could not start copying an original.");
        while (!source.atEnd()) {
            work.check();
            const auto bytes = source.read(1024 * 1024);
            ensure(!bytes.isEmpty() && target.write(bytes) == bytes.size(),
                   "Could not copy the whole file. Check available space.");
        }
        ensure(target.flush(), "Cannot save a copied file.");
    }
    ensure(media::hashFile(item.target, work) == item.hash,
           "An original changed while it was being copied.");
}
void transfer(const QString& folder, const QString& destination, bool recovery,
              const media::Work& work) {
    work.check();
    const auto root = QFileInfo(folder).canonicalFilePath();
    const QFileInfo out(destination);
    ensure(out.isAbsolute() && !root.isEmpty() && QFileInfo(root).isDir(),
           "Choose a local project and destination.");
    ensure(!out.exists() && !out.isSymLink(),
           "A project already exists there. Choose another location.");
    const auto parent = QFileInfo(out.absolutePath()).canonicalFilePath();
    ensure(!parent.isEmpty() && parent != root && !parent.startsWith(root + "/"),
           "Choose a folder outside the project.");
    QTemporaryDir stage(parent + "/Aureon-transferring-XXXXXX");
    ensure(stage.isValid(), "Choose a writable folder for your copy.");
    const auto prepared = stage.filePath("Project.aureon");
    ensure(QDir().mkdir(prepared), "Could not prepare the new copy.");
    for (auto area : {"Media", "Assets", "Takes"})
        ensure(QDir(prepared).mkdir(area), "Could not create media folders.");
    const auto library = Project::stageSnapshot(root, prepared, recovery);
    {
        auto copy = Project::open(prepared);
        const auto files = dependencies(root, library, *copy);
        for (qsizetype i = 0; i < files.size(); ++i) {
            work.check();
            copyChecked(files[i], work);
            if (work.progress)
                work.progress(int((i + 1) * 98 / files.size()));
        }
        work.check();
        copy->save();
    }
    work.check();
    ensure(QDir().rename(prepared, out.absoluteFilePath()),
           "Could not finish the copy. Choose an unused project name.");
}
} // namespace
void collectProject(const Project& project, const QString& destination, const media::Work& work) {
    transfer(project.folder(), destination, false, work);
}
void recoverProject(const QString& folder, const QString& destination, const media::Work& work) {
    transfer(folder, destination, true, work);
}
} // namespace aureon::creative

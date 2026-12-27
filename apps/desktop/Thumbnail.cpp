#include "creative/Thumbnail.hpp"
#include "Film.hpp"
#include "Studio.hpp"
#include "media/Codec.hpp"
#include "media/Stills.hpp"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace aureon::desktop {
using namespace providers;
using media::ensure;
using media::Work;
namespace {
// Frames wait in the first folder while the sheet is open. Pictures made by a model stay in Assets.
bool localPicture(const QUrl& url) {
    return url.isLocalFile() && url.host().isEmpty() && QFileInfo(url.toLocalFile()).isFile();
}
QString thumbnailPath(const QUrl& movie, int number) {
    const QFileInfo info(movie.toLocalFile());
    return info.absolutePath() + "/" + info.completeBaseName() + " thumbnail" +
           (number > 1 ? " " + QString::number(number) : QString()) + ".jpg";
}
} // namespace
QVariantList Film::covers() const {
    QVariantList rows;
    for (auto it = book.covers.crbegin(); it != book.covers.crend(); ++it)
        rows << QVariantMap{{"id", it->id},
                            {"image", image(it->digest)},
                            {"prompt", it->prompt},
                            {"origin", it->origin}};
    return rows;
}
int Film::coverJobs() const {
    return int(std::ranges::count_if(queue.entries, [this](const Job& job) {
        return job.request.cover() && (running.contains(job.id) || (job.phase == Phase::Approved &&
                                                                    job.available && queue.issue.isEmpty()));
    }));
}
QVariantList Film::coverModels(bool guided) const {
    QVariantList rows;
    const auto add = [&](const Route& r) {
        if (r.task == Task::Image && r.remote() && available(r))
            rows << modelRow(r);
    };
    // The plan costs nothing extra, so it comes first. It can also start from a frame.
    add(route("chatgpt.image"));
    for (const auto& r : guided ? coverCatalog() : catalog())
        if (!r.subscription() && !r.minRefs == !guided)
            add(r);
    return rows;
}
void Film::prepareStills(const QUrl& movie) {
    stillsWork.cancel();
    stillsWork = {};
    if (!stills.isValid() || !localPicture(movie))
        return;
    // Every visit gets its own folder, so a picture already on screen never changes.
    const auto folder = stills.filePath(QString::number(++stillSet));
    editor.inspectors.start([this, work = stillsWork, movie, folder, engine = editor.mediaEngine(),
                             viewer = editor.transport.picture()] {
        QVariantList rows;
        QString issue;
        const auto save = [&](const QImage& picture, const QString& name) {
            const auto path = folder + "/" + QString::number(rows.size()) + ".jpg";
            if (!picture.isNull() && picture.convertToFormat(QImage::Format_RGB32).save(path, "JPEG", 96))
                rows << QVariantMap{{"image", QUrl::fromLocalFile(path)}, {"name", name}};
        };
        try {
            ensure(QDir().mkpath(folder), "Cannot prepare frames from this movie.");
            save(viewer, "Viewer");
            const auto path = movie.toLocalFile();
            for (const auto& picture : media::movieStills(path, engine.inspect(path, work), 7, work))
                save(picture, {});
        } catch (const std::exception& e) {
            issue = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [this, work, movie, rows, issue] {
            if (!work.cancelled->load())
                emit stillsReady(movie, rows, issue);
        });
    });
}
void Film::makeCovers(const QString& direction, const QString& look, const QString& side,
                      const QString& model, int count, const QUrl& frame) {
    try {
        ensure(count >= 1 && count <= 4, "Make one to four thumbnails at a time.");
        const auto& r = route(model);
        ensure(r.task == Task::Image, "Choose an image model.");
        creative::ThumbnailIdea idea{editor.title(), direction, look, side, !frame.isEmpty()};
        creative::References guide;
        if (idea.guided) {
            ensure(localPicture(frame), "Choose the frame again.");
            auto picture = creative::loadPicture(frame.toLocalFile());
            if (picture.width() > 1280 || picture.height() > 1280)
                picture = picture.scaled(1280, 1280, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            guide.append({{}, {}, "Frame", creative::storeReference(folder, picture)});
        }
        QList<Request> requests;
        for (int i = 0; i < count; ++i) {
            Request q;
            q.route = model;
            q.view = coverView;
            q.style = "Set";
            q.title = count > 1 ? QString("Thumbnail %1 of %2").arg(i + 1).arg(count) : "Thumbnail";
            q.prompt = creative::thumbnailPrompt(idea, i, count);
            q.seed = int(book.covers.size()) + i + 1;
            q.references = guide;
            requests << q;
        }
        enqueue(book, requests, false);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
void Film::removeCover(const QString& id) {
    mutate([id](creative::Book& next, Project&) { next.removeCover(id); });
}
QUrl Film::previewCover(const QUrl& picture, const QString& headline, const QString& side) {
    if (!stills.isValid() || !localPicture(picture))
        return {};
    try {
        const auto path = stills.filePath(QString("preview-%1.jpg").arg(++stillSet));
        const auto made =
            creative::composeThumbnail(creative::loadPicture(picture.toLocalFile()), headline, side);
        ensure(made.save(path, "JPEG", 90), "Could not show the thumbnail.");
        if (const auto old = std::exchange(shownCover, path); !old.isEmpty())
            QFile::remove(old);
        return QUrl::fromLocalFile(path);
    } catch (const std::exception&) {
        return {};
    }
}
QUrl Film::saveCover(const QUrl& movie, const QUrl& picture, const QString& headline,
                     const QString& side) {
    try {
        ensure(localPicture(movie), "Export the movie first.");
        ensure(localPicture(picture), "Choose a picture for the thumbnail.");
        const auto bytes = creative::thumbnailFile(
            creative::composeThumbnail(creative::loadPicture(picture.toLocalFile()), headline, side));
        int number = 1;
        while (QFileInfo::exists(thumbnailPath(movie, number)))
            ++number;
        QSaveFile file(thumbnailPath(movie, number));
        ensure(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(),
               "Could not save the thumbnail beside the movie.");
        return QUrl::fromLocalFile(file.fileName());
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
        return {};
    }
}
QUrl Film::savedCover(const QUrl& movie) const {
    QUrl latest;
    for (int number = 1; movie.isLocalFile() && QFileInfo::exists(thumbnailPath(movie, number)); ++number)
        latest = QUrl::fromLocalFile(thumbnailPath(movie, number));
    return latest;
}
} // namespace aureon::desktop

#include "LocalProvider.hpp"
#include "ShotWords.hpp"
#include "Artwork.hpp"
#include "Illustration.hpp"
#include "LocalMedia.hpp"
#include "MotionRecipe.hpp"
#include "Storyboard.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::creative {
namespace {
using media::ensure;
using providers::Request;
using providers::Workload;
void drawCard(QPainter& p, const QImage& image, QRectF rectangle, double amount) {
    if (image.isNull())
        return;
    p.save();
    p.setClipRect(rectangle);
    auto size = QSizeF(image.size()).scaled(rectangle.size(), Qt::KeepAspectRatio);
    auto scaled = size * (.96 + amount * .04);
    QRectF tile({}, scaled);
    tile.moveCenter(rectangle.center());
    p.drawImage(tile, image);
    p.restore();
}
QImage board(const Request& q, const QList<QImage>& pictures, int frame, int frames, QSize size) {
    const int width = size.width();
    const int height = size.height();
    const double sx = width / 1280.;
    const double sy = height / 720.;
    const double scale = std::min(sx, sy);
    const auto t = double(frame) / std::max(1, frames - 1);
    const auto phase = (q.seed % 2) ? t : 1. - t;
    auto image = titleBackground(q.title + " " + q.prompt, q.seed, phase, size);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    if (pictures.size() == 1) {
        p.fillRect(0, 0, width, height, QColor(5, 8, 12, 204));
        drawCard(p, pictures.first(), {0, 12. * sy, double(width), 510. * sy}, phase);
    }
    if (pictures.size() > 1) {
        p.fillRect(0, 0, width, height, QColor(5, 8, 12, 108));
        const int columns = pictures.size() > 9   ? 5
                            : pictures.size() > 6 ? 4
                            : pictures.size() > 2 ? 3
                                                  : 2;
        int rows = (int(pictures.size()) + columns - 1) / columns;
        const double h = (502. * sy) / rows;
        const double w = std::min((width - 50. * sx) / columns, h * 1.20);
        for (int i = 0; i < pictures.size(); ++i) {
            const auto remaining = std::min(columns, int(pictures.size()) - (i / columns) * columns);
            const double shift = (width - remaining * w) * .5;
            drawCard(p, pictures[i],
                     {4. * sx + w * (i % columns) + shift, 30. * sy + h * (i / columns), w - 8. * sx,
                      h - 8. * sy},
                     phase);
        }
    }
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        return image;
    const int shadeTop = int(std::round(390. * sy));
    QLinearGradient shade(0, shadeTop, 0, height);
    shade.setColorAt(0, Qt::transparent);
    shade.setColorAt(1, QColor(7, 9, 13, 245));
    p.fillRect(0, shadeTop, width, height - shadeTop, shade);
    const int margin = int(std::round(45. * scale));
    const int captionTop = int(std::round(605. * sy));
    const int captionHeight = std::max(24, height - captionTop - int(std::round(26. * sy)));
    const int textWidth = std::max(64, width - 2 * margin);
    const auto title = q.title.trimmed().isEmpty() ? "Storyboard" : q.title;
    QFont font;
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(std::max(22, int(std::round(36. * scale))));
    p.setFont(font);
    p.setPen(QColor("#f3d18c"));
    const int titleWidth = std::max(64, textWidth - int(std::round(20. * sx)));
    p.drawText(QPoint(margin, int(std::round(587. * sy))),
               p.fontMetrics().elidedText(title, Qt::ElideRight, titleWidth));
    font.setWeight(QFont::Medium);
    font.setPixelSize(std::max(16, int(std::round(25. * scale))));
    p.setFont(font);
    p.setPen(Qt::white);
    auto caption = q.prompt.simplified();
    if (caption.size() > 157)
        caption = caption.left(154) + "…";
    p.drawText(QRect(margin, captionTop, textWidth, captionHeight),
               Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, caption);
    return image;
}
void makeVideo(const Workload& input, const QString& file, const media::Work& work) {
    const auto& q = input.job.request;
    const auto size = q.route == "local.motion"
                          ? QSize(1280, 720)
                          : aspectSpec(normalizeAspectRatio(q.aspectRatio)).frame720;
    auto pictures = motionPictures(input.folder, q.references, work);
    int count = q.seconds * 24;
    if (q.route == "local.canvas") {
        const auto recipe = q.model.isEmpty() ? directMotion(q.prompt, int(pictures.size()))
                                              : readMotion(q.model.toUtf8(), int(pictures.size()));
        return writeMotion(
            file, count, Rate(),
            [&](int frame) { return motionFrame(recipe, pictures, frame, count, q.seed, size); }, work,
            size);
    }
    writeMotion(
        file, count, Rate(),
        [&](int frame) {
            if (q.route == "local.story")
                return board(q, pictures, frame, count, size);
            const auto scene = q.style == "Follow"   ? Scene::Follow
                               : q.style == "Strike" ? Scene::Strike
                                                     : Scene::Wide;
            const double duration = scene == Scene::Wide ? 4. : scene == Scene::Follow ? 5. : 3.;
            return deck(scene, duration * frame / count, q.seed % 5);
        },
        work, size);
}
QString stage(const QString& folder, const QString& original, const QString& digest,
              const QString& suffix, const media::Work& work) {
    const auto destination = takePath(folder, digest, suffix);
    if (!QFileInfo::exists(destination)) {
        QTemporaryDir stage(QFileInfo(destination).absolutePath() + "/Aureon-staging-XXXXXX");
        ensure(stage.isValid(), "The Takes folder is not available.");
        const auto copy = stage.filePath("incoming." + suffix);
        ensure(QFile::copy(original, copy), "Cannot stage the new take.");
        ensure(media::hashFile(copy, work) == digest.toStdString(),
               "The downloaded file changed before it could be saved.");
        work.check();
        media::publish(copy, destination);
    }
    ensure(media::hashFile(destination, work) == digest.toStdString(),
           "Another take at this location has changed.");
    return destination;
}
} // namespace
QList<QImage> motionPictures(const QString& folder, const References& references,
                             const media::Work& work) {
    QList<QImage> result;
    for (const auto& pin : references) {
        const auto path = referencePath(folder, pin.digest);
        ensure(media::hashFile(path, work) == pin.digest.toStdString(),
               "A pinned reference is missing or changed.");
        result << loadPicture(path).scaled(1280, 960, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return result;
}
void renderTitle(const QString& folder, const Shot& card, const QString& path, const media::Work& work,
                 const QString& aspectRatio) {
    providers::Job local;
    local.request = providers::motion(card, "local.story", card.number(), aspectRatio);
    makeVideo({folder, local}, path, work);
}
media::Asset materialize(const QString& folder, const Take& take, const media::Engine& engine,
                         const media::Work& work) {
    const auto path = takePath(folder, take.digest, take.suffix);
    auto asset = engine.ingest(folder, path, Origin::Link, take.digest.toStdString(), work);
    asset.file.source.id = take.id.toStdString();
    asset.file.name = (take.label + "." + take.suffix).toStdString();
    asset.file.locator = ("Takes/" + take.digest + "." + take.suffix).toStdString();
    asset.file.origin = take.sample ? Origin::Sample : Origin::Copy;
    validateFile(asset.file);
    return asset;
}
namespace {
Take finishTake(const QString& folder, const media::Asset& candidate, const QString& file, Take take,
                const media::Work& work) {
    take.frames = candidate.file.source.frames;
    take.digest = QString::fromStdString(candidate.file.digest);
    take.suffix = QFileInfo(file).suffix().toLower();
    if (!take.sound)
        take.poster = storeReference(folder, candidate.preview->frame(candidate.file.source.frames / 3));
    stage(folder, file, take.digest, take.suffix, work);
    return take;
}
} // namespace
Take importFootage(const QString& folder, const Shot& card, const media::Engine& engine,
                   const QString& path, const media::Work& work) {
    ensure(!card.archived, "Select an active shot.");
    auto candidate = engine.ingest(folder, path, Origin::Link, {}, work);
    ensure(!candidate.file.source.audioOnly, "Choose a video for this shot. Add audio in Sound.");
    Take take;
    take.id = fresh();
    take.operation = fresh();
    take.shot = card.id;
    take.revision = card.number();
    take.route = "import";
    take.label = QFileInfo(path).completeBaseName().left(170);
    take.prompt = card.current().prompt;
    take.references = card.current().references;
    return finishTake(folder, candidate, path, std::move(take), work);
}
providers::Result acceptOutput(const Workload& input, const media::Engine& engine, const QString& file,
                               const media::Work& work) {
    const auto& job = input.job;
    const auto& q = job.request;
    const auto& r = providers::route(q.route);
    if (r.task == providers::Task::Image)
        return {{}, storeReference(input.folder, loadPicture(file))};
    auto candidate =
        engine.ingest(input.folder, file, Origin::Link, {}, media::Work{work.cancelled, {}});
    const bool sound = r.task == providers::Task::Sound || r.task == providers::Task::Voice;
    ensure(candidate.file.source.audioOnly == sound, "The provider returned a different media type.");
    QString acceptedFile = file;
    QTemporaryDir normDir;
    // A line of narration gets the level of the one it replaces later.
    if (input.normalizeAudio && r.task != providers::Task::Voice && candidate.file.source.hasAudio && normDir.isValid()) {
        const QString suffix = QFileInfo(file).suffix().toLower();
        const QString leveled = normDir.filePath("leveled." + (suffix.isEmpty() ? QString("wav") : suffix));
        if (media::normalizeAudioFile(file, leveled, sound, work, takeLoudness(q))) {
            candidate =
                engine.ingest(input.folder, leveled, Origin::Link, {}, media::Work{work.cancelled, {}});
            acceptedFile = leveled;
        }
    }
    Take take;
    take.id = job.id;
    take.operation = job.id;
    take.revision = q.revision;
    take.shot = q.shot;
    take.route = q.route;
    take.label = q.title;
    take.prompt = q.prompt;
    take.references = q.references;
    take.base = providers::baseTake(q);
    take.sample = r.service == providers::Service::Local && q.route != "local.canvas";
    take.sound = sound;
    take = finishTake(input.folder, candidate, acceptedFile, std::move(take), work);
    return {take, {}};
}
void speakLine(const QString& file, const QString& text, const media::Work& work) {
    // From a file, so no line can look like an option.
    QFile words(file + ".txt");
    ensure(words.open(QIODevice::WriteOnly) && words.write(QString(text).remove("[[").toUtf8()) > 0 && words.flush(), "Cannot stage a local take.");
    QProcess say;
    say.setStandardInputFile(QProcess::nullDevice());
    say.start("/usr/bin/say", {"-o", file, "--file-format=WAVE", "--data-format=LEI16@48000", "-f", words.fileName()});
    ensure(say.waitForStarted(5000), "This Mac’s voice needs macOS.");
    for (int waited = 0; say.state() != QProcess::NotRunning; waited += 50) {
        say.waitForFinished(50);
        if (work.cancelled->load() || waited > 60000) {
            say.kill();
            say.waitForFinished(3000);
            work.check();
        }
    }
    ensure(say.exitStatus() == QProcess::NormalExit && say.exitCode() == 0, "This Mac could not say the line. Choose a voice in System Settings under Accessibility.");
}
providers::Result localResult(const Workload& input, const media::Engine& engine,
                              const media::Work& work) {
    const auto& q = input.job.request;
    const auto& r = providers::route(q.route);
    ensure(r.service == providers::Service::Local && input.job.seal == providers::digest(q),
           "Review the local request first.");
    work.check();
    if (q.route == "local.playground")
        return drawReference(input, work);
    if (r.task == providers::Task::Image)
        return {{}, storeReference(input.folder, study(q.style, q.view, q.prompt, q.seed % 12))};
    QTemporaryDir temp;
    ensure(temp.isValid(), "Cannot stage a local take.");
    auto file = temp.filePath(r.task == providers::Task::Motion ? "story.mov" : "cue.wav");
    if (r.task == providers::Task::Sound)
        writeSound(file, q.style, q.seconds * sampleRate, q.seed, work);
    else if (r.task == providers::Task::Voice)
        speakLine(file, q.prompt, work);
    else
        makeVideo(input, file, work);
    return acceptOutput(input, engine, file, work);
}
} // namespace aureon::creative

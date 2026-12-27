#include "Illustration.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QProcess>

namespace aureon::creative {
using media::ensure;
namespace {
constexpr auto maxPng = 32 * 1024 * 1024;
}
QByteArray referencePng(const QString& folder, const Reference& ref, const media::Work& work) {
    const auto file = referencePath(folder, ref.digest);
    ensure(QFileInfo(file).isFile() && media::hashFile(file, work) == ref.digest.toStdString(),
           "The approved reference is missing or changed.");
    auto image = loadPicture(file);
    if (image.width() > 1280 || image.height() > 1280)
        image = image.scaled(1280, 1280, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QBuffer png;
    ensure(png.open(QIODevice::WriteOnly) && image.save(&png, "PNG"),
           "Could not prepare this reference.");
    return png.data();
}
QByteArray illustrationInput(const QString& folder, const QString& prompt, const References& refs,
                             const media::Work& work) {
    ensure(refs.size() <= 1 && !prompt.trimmed().isEmpty() && prompt.size() <= 3500,
           "Choose one reference and a shorter description.");
    QJsonObject obj{{"prompt", prompt}};
    if (!refs.isEmpty())
        obj["reference"] = QString::fromLatin1(referencePng(folder, refs.first(), work).toBase64());
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}
QImage decodeIllustration(const QByteArray& bytes) {
    ensure(!bytes.isEmpty() && bytes.size() <= maxPng, "The system returned an invalid image.");
    QBuffer source;
    source.setData(bytes);
    ensure(source.open(QIODevice::ReadOnly), "Could not read the approved image.");
    QImageReader reader(&source, "PNG");
    reader.setAutoDetectImageFormat(false);
    const auto size = reader.size();
    ensure(!size.isEmpty() && size.width() <= 4096 && size.height() <= 4096,
           "Choose a valid image up to 4096 pixels wide and high.");
    if (size.width() > 2048 || size.height() > 2048)
        reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio));
    auto image = reader.read();
    ensure(!image.isNull(), "Could not read the approved image.");
    return image;
}
providers::Result drawReference(const providers::Workload& input, const media::Work& work) {
    const auto& q = input.job.request;
    auto payload = illustrationInput(input.folder, q.prompt, q.references, work);
    work.check();
    QProcess helper;
    const auto exe = QCoreApplication::applicationDirPath() + "/LocalIllustrator";
    ensure(QFileInfo(exe).isExecutable(),
           "Image Playground requires a supported Mac. You can also import a reference.");
    helper.setStandardErrorFile(QProcess::nullDevice());
    helper.start(exe);
    ensure(helper.waitForStarted(5000), "Could not open Image Playground.");
    QElapsedTimer timer;
    timer.start();
    try {
        ensure(helper.write(payload) == payload.size(), "Could not prepare the image description.");
        helper.closeWriteChannel();
        while (helper.state() != QProcess::NotRunning) {
            helper.waitForFinished(120);
            work.check();
            ensure(helper.bytesAvailable() <= maxPng && timer.elapsed() < 20 * 60 * 1000,
                   "Image Playground took too long or returned a file that was too large.");
        }
        work.check();
        ensure(helper.exitStatus() == QProcess::NormalExit,
               "Image Playground stopped. Reopen it or import an image.");
        if (helper.exitCode() == 2)
            return {{}, {}, true};
        ensure(helper.exitCode() != 77,
               "Image Playground is unavailable. Check Apple Intelligence or import your own image.");
        ensure(helper.exitCode() == 0,
               "Image Playground could not return the selected picture. Import an image instead.");
        return {{}, storeReference(input.folder, decodeIllustration(helper.readAllStandardOutput()))};
    } catch (...) {
        if (helper.state() != QProcess::NotRunning) {
            helper.kill();
            helper.waitForFinished(2500);
        }
        throw;
    }
}
} // namespace aureon::creative

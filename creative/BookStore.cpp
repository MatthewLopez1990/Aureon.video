#include "Book.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonDocument>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>

namespace aureon::creative {
using media::ensure;
using Object = QJsonObject;
using Array = QJsonArray;
namespace {
Array list(const Object& data, const QString& key) {
    ensure(data[key].isArray(), "Missing project list.");
    return data[key].toArray();
}
QString contentPath(const QString& folder, const QString& area, const QString& hash,
                    const QString& extension) {
    ensure(validDigest(hash), "Invalid reference file.");
    const auto base = QFileInfo(folder).canonicalFilePath();
    const auto root = base + "/" + area;
    const auto file = root + "/" + hash + "." + extension;
    ensure(!base.isEmpty() && !QFileInfo(root).isSymLink() && !QFileInfo(file).isSymLink(),
           "Invalid reference location.");
    return file;
}
} // namespace
bool validDigest(const QString& hash) {
    static const QRegularExpression valid("\\A[a-f0-9]{64}\\z");
    return valid.match(hash).hasMatch();
}
QString referencePath(const QString& folder, const QString& hash) {
    return contentPath(folder, "Assets", hash, "png");
}
QString takePath(const QString& folder, const QString& hash, const QString& suffix) {
    ensure(QStringList{"mp4", "mov", "3gp", "3g2", "mts", "m2ts", "ts", "avi", "mxf", "m4v", "webm",
                       "wav", "mp3", "m4a", "flac", "mkv", "ogg", "aac"}
               .contains(suffix),
           "Unsupported take file.");
    return contentPath(folder, "Takes", hash, suffix);
}
QImage loadPicture(const QString& file) {
    const QFileInfo path(file);
    ensure(path.isAbsolute() && path.isFile() && path.size() <= 40 * 1024 * 1024,
           "Choose a local reference image up to 40 MB.");
    QImageReader reader(file);
    const auto format = reader.format().toLower();
    ensure(format == "jpeg" || format == "jpg" || format == "png" || format == "webp",
           "Choose a PNG, JPEG or supported WebP image.");
    const auto size = reader.size();
    ensure(size.isValid() && size.width() <= 10000 && size.height() <= 10000 &&
               qint64(size.width()) * size.height() <= 48000000,
           "Choose an image up to 48 megapixels.");
    reader.setAutoTransform(true);
    if (size.width() > 2048 || size.height() > 2048)
        reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio));
    auto image = reader.read();
    ensure(!image.isNull(), "This image could not be decoded.");
    return image;
}
QString storeReference(const QString& project, const QImage& input) {
    ensure(!input.isNull(), "Select an image first.");
    // Draw to a fresh image to keep source metadata out of approved reference copies.
    QImage normalized(input.size(), QImage::Format_ARGB32);
    normalized.fill(Qt::transparent);
    {
        QPainter p(&normalized);
        p.drawImage(0, 0, input);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    ensure(buffer.open(QIODevice::WriteOnly) && normalized.save(&buffer, "PNG"),
           "Could not prepare the reference.");
    const QString hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
    auto file = referencePath(project, hash);
    ensure(QDir().mkpath(QFileInfo(file).absolutePath()), "Cannot create the project’s Assets folder.");
    if (!QFileInfo::exists(file)) {
        QTemporaryFile output(QFileInfo(file).absolutePath() + "/Aureon-image-XXXXXX");
        ensure(output.open() && output.write(bytes) == bytes.size() && output.flush(),
               "Cannot write this reference.");
        output.close();
        try {
            media::publish(output.fileName(), file);
        } catch (const std::exception&) {
            // Another worker can publish this exact frame between our check and atomic rename.
            if (!QFileInfo(file).isFile() || QFileInfo(file).isSymLink() ||
                media::hashFile(file, {}) != hash.toStdString())
                throw;
        }
    } else
        ensure(media::hashFile(file, {}) == hash.toStdString(), "This reference has changed on disk.");
    return hash;
}
QJsonArray pins(const References& values) {
    Array array;
    for (const auto& pin : values)
        array.append(Object{
            {"asset", pin.asset}, {"version", pin.version}, {"view", pin.view}, {"digest", pin.digest}});
    return array;
}
References readPins(const Array& list) {
    ensure(list.size() <= 16, "Too many references.");
    References refs;
    for (const auto& entry : list) {
        auto v = entry.toObject();
        ensure(validDigest(v["digest"].toString()), "Reference digest is missing.");
        refs.append({v["asset"].toString(), v["version"].toString(), v["view"].toString(),
                     v["digest"].toString()});
    }
    return refs;
}
QByteArray Book::encode() const {
    validate();
    Array items, cards, outputs;
    for (const auto& a : assets) {
        Array versions;
        for (const auto& v : a.versions)
            versions.append(Object{{"id", v.id},
                                   {"name", v.view},
                                   {"digest", v.digest},
                                   {"origin", v.origin},
                                   {"number", v.number},
                                   {"approved", v.approved},
                                   {"removed", v.removed}});
        Object directions;
        for (auto it = a.directions.cbegin(); it != a.directions.cend(); ++it)
            directions.insert(it.key(), it.value());
        items.append(Object{{"id", a.id},
                            {"directions", directions},
                            {"kind", a.kind},
                            {"name", a.name},
                            {"alias", a.alias},
                            {"notes", a.notes},
                            {"versions", versions}});
    }
    for (const auto& shot : shots) {
        Array history;
        for (const auto& rev : shot.history) {
            Object entry{{"title", rev.title},
                         {"prompt", rev.prompt},
                         {"seconds", rev.seconds},
                         {"refs", pins(rev.references)}};
            if (!rev.scene.isEmpty())
                entry.insert("scene", rev.scene);
            history.append(entry);
        }
        cards.append(Object{{"id", shot.id},
                            {"history", history},
                            {"choice", shot.choice},
                            {"archived", shot.archived}});
    }
    for (const auto& t : takes) {
        Object row{{"id", t.id},
                   {"operation", t.operation},
                   {"shot", t.shot},
                   {"route", t.route},
                   {"label", t.label},
                   {"prompt", t.prompt},
                   {"digest", t.digest},
                   {"suffix", t.suffix},
                   {"poster", t.poster},
                   {"revision", t.revision},
                   {"index", t.index},
                   {"frames", t.frames},
                   {"refs", pins(t.references)},
                   {"late", t.late},
                   {"sound", t.sound},
                   {"cancelled", t.cancelled},
                   {"sample", t.sample},
                              {"removed", t.removed}};
        if (!t.base.isEmpty())
            row["base"] = t.base;
        if (t.shape != Shape{})
            row["shape"] = encodeShape(t.shape);
        outputs.append(row);
    }
    Object root{{"version", 1},
                {"aspectRatio", aspectRatio},
                {"assets", items},
                {"shots", cards},
                {"takes", outputs},
                {"drafting", drafting},
                {"scripts", Array::fromStringList(scripts)}};
    if (!covers.isEmpty()) {
        Array pictures;
        for (const auto& cover : covers)
            pictures.append(Object{{"id", cover.id},
                                   {"digest", cover.digest},
                                   {"prompt", cover.prompt},
                                   {"origin", cover.origin}});
        root.insert("covers", pictures);
    }
    if (shared != SharedDirection{})
        root.insert("shared", Object{{"look", shared.look},
                                     {"narrator", shared.narrator},
                                     {"music", shared.music}});
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
Book Book::parse(const QByteArray& bytes) {
    const auto root = QJsonDocument::fromJson(bytes).object();
    ensure(root["version"].toInt() == 1, "Unknown creative document version.");
    Book book;
    book.aspectRatio = root.contains("aspectRatio")
                           ? normalizeAspectRatio(root["aspectRatio"].toString())
                           : QStringLiteral("16:9");
    for (const auto& entry : list(root, "scripts"))
        book.scripts.append(entry.toString());
    book.drafting = root["drafting"].toBool();
    const auto shared = root["shared"].toObject();
    book.shared = {shared["look"].toString(), shared["narrator"].toString(), shared["music"].toBool()};
    for (const auto& value : list(root, "assets")) {
        const auto a = value.toObject();
        Asset asset{a["id"].toString(),    a["kind"].toString(),  a["name"].toString(),
                    a["alias"].toString(), a["notes"].toString(), {}};
        if (a.contains("directions")) {
            ensure(a["directions"].isObject(), "Invalid view directions.");
            const auto directions = a["directions"].toObject();
            for (auto it = directions.begin(); it != directions.end(); ++it)
                asset.directions.insert(it.key(), it.value().toString());
        }
        for (auto entry : list(a, "versions")) {
            auto v = entry.toObject();
            asset.versions.append(View{v["id"].toString(), v["name"].toString(), v["digest"].toString(),
                                       v["origin"].toString(), v["number"].toInt(),
                                       v["approved"].toBool(), v["removed"].toBool()});
        }
        book.assets.append(asset);
    }
    for (const auto& entry : list(root, "shots")) {
        const auto c = entry.toObject();
        Shot card{c["id"].toString(), {}, c["choice"].toString(), c["archived"].toBool()};
        for (const auto& value : list(c, "history")) {
            const auto r = value.toObject();
            card.history.append(ShotVersion{r["title"].toString(), r["prompt"].toString(),
                                            r["seconds"].toInt(), readPins(list(r, "refs")),
                                            r["scene"].toString()});
        }
        book.shots.append(card);
    }
    for (const auto& entry : list(root, "takes")) {
        const auto t = entry.toObject();
        book.takes.append(Take{t["id"].toString(), t["operation"].toString(), t["shot"].toString(),
                               t["route"].toString(), t["label"].toString(), t["prompt"].toString(),
                               t["digest"].toString(), t["suffix"].toString(), t["poster"].toString(),
                               t["revision"].toInt(), t["index"].toInt(), t["frames"].toInt(),
                               readPins(list(t, "refs")), t["late"].toBool(), t["sound"].toBool(),
                               t["cancelled"].toBool(), t["sample"].toBool(), t["removed"].toBool(),
                               t["base"].toString(), parseShape(t["shape"].toObject())});
    }
    for (const auto& entry : root["covers"].toArray()) {
        const auto cover = entry.toObject();
        book.covers.append(Cover{cover["id"].toString(), cover["digest"].toString(),
                                 cover["prompt"].toString(), cover["origin"].toString()});
    }
    book.validate();
    book.trimHistory();
    return book;
}
Book Book::open(const Project& project) {
    auto record = project.document("production");
    auto book = record.version > 0 ? parse(QByteArray::fromStdString(record.body)) : Book{};
    book.versionStamp = record.version;
    return book;
}
Document Book::document() const {
    return {"production", versionStamp, encode().toStdString()};
}
void Book::store(Project& project) {
    project.put({document()});
    ++versionStamp;
}
} // namespace aureon::creative

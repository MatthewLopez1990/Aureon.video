#include "MediaFile.hpp"
#include "Project.hpp"
#include <QDir>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUuid>

namespace aureon {
Id newId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
}

void validateFile(const MediaFile& file) {
    static const QRegularExpression hex("^[a-f0-9]{64}$");
    if (!hex.match(QString::fromStdString(file.digest)).hasMatch() || file.source.id.empty() ||
        (file.source.audioOnly
             ? (!file.source.hasAudio || file.width != 0 || file.height != 0)
             : (file.width < 1 || file.width > 8192 || file.height < 1 || file.height > 8192)) ||
        file.name.empty() || file.name.size() > 1024 || file.locator.size() > 16384 ||
        file.locator.find('\0') != std::string::npos ||
        !QJsonDocument::fromJson(QByteArray::fromStdString(file.streamInfo)).isObject())
        throw std::runtime_error("Invalid media record.");
    if (file.origin == Origin::Link) {
        if (!QDir::isAbsolutePath(QString::fromStdString(file.locator)))
            throw std::runtime_error("A linked file needs an absolute path.");
        return;
    }
    const auto path = QString::fromStdString(file.locator);
    static const QRegularExpression managed(
        "^(Media|Takes)/"
        "[a-f0-9]{64}\\.(mov|mp4|3gp|3g2|mts|m2ts|ts|avi|mxf|m4v|mkv|webm|wav|mp3|flac|ogg|aac|m4a)$");
    if ((file.origin != Origin::Copy && file.origin != Origin::Sample) ||
        !managed.match(path).hasMatch() ||
        !path.contains("/" + QString::fromStdString(file.digest) + "."))
        throw std::runtime_error("Invalid managed media location.");
}

namespace sql {
void insertMedia(const Database& db, const MediaFile& media) {
    validateFile(media);
    Statement insert(db, "INSERT INTO media VALUES(?,?,?,?,?,?,?,?,?,?,?,?)");
    insert.bind(1, media.source.id);
    insert.bind(2, media.digest);
    insert.bind(3, media.name);
    insert.bind(4, media.locator);
    insert.bind(5, int(media.origin));
    insert.bind(6, media.width);
    insert.bind(7, media.height);
    insert.bind(8, media.source.rate.numerator());
    insert.bind(9, media.source.rate.denominator());
    insert.bind(10, media.source.frames);
    insert.bind(11, media.source.hasAudio);
    insert.bind(12, media.streamInfo);
    insert.run();
}

MediaFile readMedia(const Database& db, const Id& id) {
    Statement get(
        db, "SELECT digest,name,locator,origin,width,height,rate_num,rate_den,frames,has_audio,streams "
            "FROM media WHERE id=?");
    get.bind(1, id);
    if (!get.row())
        throw std::runtime_error("The project has lost a media record.");
    Source source{id, Rate(get.integer(6), get.integer(7)), get.integer(8), bool(get.integer(9)),
                  get.integer(4) == 0};
    MediaFile media{source,         get.text(0),    get.text(1), get.text(2), Origin(get.integer(3)),
                    get.integer(4), get.integer(5), get.text(10)};
    validateFile(media);
    return media;
}
} // namespace sql
} // namespace aureon

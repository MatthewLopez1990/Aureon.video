#include "YouTube.hpp"
#include "creative/Thumbnail.hpp"
#include "providers/Connections.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QUuid>

namespace aureon::desktop {
namespace {
QString encoded(const QByteArray& bytes) {
    return QString::fromLatin1(
        bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
QString nonce() {
    std::array<quint32, 8> random;
    QRandomGenerator::system()->generate(random.begin(), random.end());
    return encoded(QByteArray(reinterpret_cast<const char*>(random.data()), sizeof(random)));
}
QNetworkRequest request(const QUrl& url, const QByteArray& type, const QByteArray& token = {}) {
    QNetworkRequest req(url);
    req.setTransferTimeout(90000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("Content-Type", type);
    if (!token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + token);
    return req;
}
bool uploadEndpoint(const QUrl& url) {
    return url.isValid() && url.scheme() == "https" && url.port(443) == 443 &&
           url.userInfo().isEmpty() &&
           (url.host() == "www.googleapis.com" || url.host() == "youtube.googleapis.com") &&
           url.path() == "/upload/youtube/v3/videos";
}
} // namespace
YouTube::YouTube(QObject* parent, QNetworkAccessManager* transport, Browser open,
                 std::shared_ptr<providers::Vault> vault)
    : QObject(parent), secrets(vault ? vault : providers::platformVault()),
      network(transport ? transport : new QNetworkAccessManager(this)),
      browser(open ? open : Browser(QDesktopServices::openUrl)) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { finish("Sign-in timed out. Try again."); });
    connect(&server, &QTcpServer::newConnection, this, [this] {
        while (auto* socket = server.nextPendingConnection()) {
            socket->setReadBufferSize(16384);
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { receive(socket); });
            QTimer::singleShot(10000, socket, &QTcpSocket::abort);
        }
    });
    const auto config = qEnvironmentVariable("AUREON_YOUTUBE_CLIENT_JSON");
    if (!config.isEmpty())
        configure(QUrl::fromLocalFile(config));
}
void YouTube::finish(QString message) {
    server.close();
    timeout.stop();
    state.clear();
    verifier.clear();
    if (pending) {
        auto* reply = std::exchange(pending, nullptr);
        reply->abort();
        reply->deleteLater();
    }
    movie.close();
    status = message;
    emit changed();
}
void YouTube::cancel() {
    token.clear();
    persisted = false;
    captionAccess = false;
    recordId.clear();
    session.clear();
    account.clear();
    channelId.clear();
    audience.clear();
    movieId.clear();
    thumbnail.clear();
    subtitles.clear();
    result.clear();
    finish({});
}
void YouTube::configure(const QUrl& json) {
    if (running())
        return;
    cancel();
    client.clear();
    secret.clear();
    QFile file(json.toLocalFile());
    if (json.isLocalFile() && file.open(QIODevice::ReadOnly) && file.size() <= 65536) {
        const auto installed = QJsonDocument::fromJson(file.readAll()).object()["installed"].toObject();
        const auto id = installed["client_id"].toString();
        if (id.endsWith(".apps.googleusercontent.com")) {
            client = id;
            secret = installed["client_secret"].toString();
        }
    }
    finish(configured() ? "Desktop client ready." : "Select a Google OAuth Desktop app JSON file.");
}
void YouTube::signIn() {
    if (running() || !configured() || signedIn())
        return;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return finish("Could not open the local sign-in callback.");
    redirect = "http://127.0.0.1:" + QString::number(server.serverPort()) + "/";
    captionAccess = !subtitles.isEmpty();
    state = nonce();
    verifier = nonce();
    const auto challenge =
        encoded(QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256));
    QUrl url("https://accounts.google.com/o/oauth2/v2/auth");
    url.setQuery(
        QUrlQuery{{"client_id", client},
                  {"redirect_uri", redirect},
                  {"response_type", "code"},
                  {"scope", QString("https://www.googleapis.com/auth/youtube.upload "
                                    "https://www.googleapis.com/auth/youtube.readonly") +
                                (!captionAccess
                                     ? QString()
                                     : QString(" https://www.googleapis.com/auth/youtube.force-ssl"))},
                  {"prompt", "select_account consent"},
                  {"state", state},
                  {"code_challenge", challenge},
                  {"code_challenge_method", "S256"}});
    timeout.start(180000);
    status = "Choose a YouTube account in your browser.";
    emit changed();
    if (!browser(url))
        finish("Could not open your browser.");
}
void YouTube::receive(QTcpSocket* socket) {
    if (!socket->canReadLine())
        return;
    const auto line = socket->readLine().split(' ');
    const auto target = QUrl::fromEncoded(line.value(1));
    const QUrlQuery query(target);
    const auto code = query.queryItemValue("code", QUrl::FullyDecoded);
    const bool valid = server.isListening() && line.value(0) == "GET" && target.path() == "/" &&
                       target.isRelative() && query.queryItemValue("state") == state;
    socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nCache-Control: "
                  "no-store\r\nConnection: close\r\n\r\nReturn to Aureon.video to check sign-in.");
    socket->disconnectFromHost();
    if (!valid)
        return;
    server.close();
    timeout.stop();
    if (code.isEmpty())
        return finish("Sign-in cancelled.");
    exchange(code);
}
void YouTube::exchange(const QString& code) {
    const auto pair = [](const QString& value) { return QUrl::toPercentEncoding(value); };
    QByteArray body = "grant_type=authorization_code&client_id=" + pair(client) +
                      "&redirect_uri=" + pair(redirect) + "&code=" + pair(code) +
                      "&code_verifier=" + pair(verifier);
    if (!secret.isEmpty())
        body += "&client_secret=" + pair(secret);
    auto req = request(QUrl("https://oauth2.googleapis.com/token"), "application/x-www-form-urlencoded");
    watch(network->post(req, body), &YouTube::authenticated);
}
void YouTube::watch(QNetworkReply* reply, Handler next) {
    pending = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, next] {
        if (reply != pending)
            return;
        pending = nullptr;
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (http == 308 && next == &YouTube::offsetReceived)
            return offsetReceived(reply);
        if (reply->error() != QNetworkReply::NoError || http < 200 || http >= 300) {
            if (!result.isEmpty())
                return finish(
                    "Video uploaded. An attachment failed. Add missing files in YouTube Studio.");
            if (next == &YouTube::identified) {
                account.clear();
                token.clear();
                return finish("Could not check the YouTube channel. Sign in again.");
            }
            if (http == 401) {
                account.clear();
                token.clear();
            }
            if (resumable() && next != &YouTube::authenticated && (http == 404 || http == 410)) {
                clearRecord();
                session.clear();
                return finish("Session expired. Check YouTube Studio before starting over.");
            }
            if (resumable())
                return finish(persisted ? "Transfer interrupted. Resume checks the saved offset first."
                                        : "Transfer interrupted. Keep this window open to resume. The "
                                          "vault is unavailable.");
            return finish(
                http == 403 ? "Access denied. Check YouTube API access, consent and quota."
                : http == 401
                    ? "Sign in again to publish."
                    : QString(
                          "Google request failed (%1). Check YouTube Studio before retrying an upload.")
                          .arg(http));
        }
        (this->*next)(reply);
    });
    emit changed();
}
void YouTube::authenticated(QNetworkReply* reply) {
    token = QJsonDocument::fromJson(reply->readAll()).object()["access_token"].toString().toUtf8();
    if (token.isEmpty())
        return finish("Google did not grant upload access.");
    auto req = request(QUrl("https://youtube.googleapis.com/youtube/v3/channels?part=snippet&mine=true"),
                       "application/json", token);
    status = "Checking channel…";
    account.clear();
    watch(network->get(req), &YouTube::identified);
}
void YouTube::identified(QNetworkReply* reply) {
    auto items = QJsonDocument::fromJson(reply->readAll()).object()["items"].toArray();
    auto item = items.first().toObject();
    auto id = item["id"].toString();
    if (items.size() != 1 || id.isEmpty() || (!channelId.isEmpty() && id != channelId)) {
        token.clear();
        return finish("Sign in with the single YouTube channel that owns this upload.");
    }
    channelId = id;
    account = item["snippet"].toObject()["title"].toString(id);
    finish("Check your channel and visibility before uploading.");
}
namespace {
QByteArray readFile(const QUrl& url, qint64 most) {
    QFile file(url.toLocalFile());
    if (!url.isLocalFile() || !url.host().isEmpty() || !QFileInfo(file).isFile() ||
        !file.open(QIODevice::ReadOnly) || file.size() > most)
        return {};
    return file.readAll();
}
QByteArray pictureType(const QByteArray& bytes) {
    return bytes.startsWith(QByteArray::fromHex("89504e470d0a1a0a")) ? "image/png"
           : bytes.startsWith(QByteArray::fromHex("ffd8ff"))         ? "image/jpeg"
                                                                     : "";
}
// Pictures over YouTube's limit are saved again as a smaller JPEG.
QByteArray readCover(const QUrl& url) {
    const auto bytes = readFile(url, 64 * 1024 * 1024);
    if (pictureType(bytes).isEmpty() || bytes.size() <= creative::thumbnailLimit)
        return pictureType(bytes).isEmpty() ? QByteArray() : bytes;
    try {
        return creative::thumbnailFile(
            QImage::fromData(bytes).scaled(1920, 1080, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } catch (const std::exception&) {
        return {};
    }
}
} // namespace
void YouTube::attachments(const QUrl& cover, const QUrl& track, const QString& lang) {
    if (running() || !result.isEmpty())
        return;
    thumbnail = readCover(cover);
    thumbnailType = pictureType(thumbnail);
    if (!cover.isEmpty() && thumbnail.isEmpty())
        return finish("Choose a PNG or JPEG picture for the thumbnail.");
    if (!track.isEmpty() && !canAddCaptions()) {
        subtitles.clear();
        return finish("Sign in again to add captions. YouTube asks for that permission first.");
    }
    subtitles = readFile(track, 10 * 1024 * 1024);
    language = lang.trimmed();
    if (!track.isEmpty() &&
        (!subtitles.contains("-->") || subtitles.contains(char(0)) ||
         !QRegularExpression("^[a-zA-Z]{2,3}(-[a-zA-Z0-9]{2,8})*$").match(language).hasMatch())) {
        subtitles.clear();
        return finish("Choose an SRT or WebVTT file up to 10 MB and a language code.");
    }
    finish({});
}
void YouTube::publish(const QUrl& file, QString title, QString description, QString privacy, bool kids,
                      bool synthetic) {
    if (running() || !signedIn() || account.isEmpty() || resumable() || !result.isEmpty())
        return;
    if (savedTransfer(file))
        return finish("A transfer already exists for this movie. Restore it before signing in.");
    title = title.trimmed();
    if (!QStringList{"private", "unlisted", "public"}.contains(privacy) || title.isEmpty() ||
        title.size() > 100 || description.toUtf8().size() > 5000 ||
        (title + description).contains(QRegularExpression("[<>]")))
        return finish("Check visibility, title and description. Remove angle brackets.");
    movie.setFileName(file.toLocalFile());
    const QFileInfo info(movie);
    const auto ext = info.suffix().toLower();
    if (!file.isLocalFile() || !info.isFile() || (ext != "mp4" && ext != "mov") ||
        !movie.open(QIODevice::ReadOnly) || movie.size() <= 0)
        return finish("Re-export the movie before publishing.");
    audience = privacy;
    bytes = movie.size();
    modified = info.lastModified().toMSecsSinceEpoch();
    mime = ext == "mov" ? "video/quicktime" : "video/mp4";
    QJsonObject snippet{{"title", title}, {"description", description}, {"categoryId", "22"}};
    QJsonObject visibility{{"privacyStatus", privacy},
                           {"selfDeclaredMadeForKids", kids},
                           {"containsSyntheticMedia", synthetic}};
    auto req = request(QUrl("https://www.googleapis.com/upload/youtube/v3/"
                            "videos?uploadType=resumable&part=snippet,status&notifySubscribers=false"),
                       "application/json", token);
    req.setRawHeader("X-Upload-Content-Type", mime);
    req.setRawHeader("X-Upload-Content-Length", QByteArray::number(movie.size()));
    status = "Preparing upload…";
    watch(network->post(req, QJsonDocument(QJsonObject{{"snippet", snippet}, {"status", visibility}})
                                 .toJson(QJsonDocument::Compact)),
          &YouTube::stream);
}
void YouTube::stream(QNetworkReply* reply) {
    const auto url = QUrl::fromEncoded(reply->rawHeader("Location"));
    if (!uploadEndpoint(url))
        return finish("Unexpected upload address. The movie was not sent.");
    session = url;
    recordId = transferKey(QUrl::fromLocalFile(movie.fileName()));
    try {
        QJsonObject data{{"session", url.toString(QUrl::FullyEncoded)},
                         {"channel", channelId},
                         {"privacy", audience}};
        secrets->save(recordId, QJsonDocument(data).toJson(QJsonDocument::Compact));
        QSettings().setValue(recordId, true);
        persisted = true;
    } catch (const std::exception&) {
        persisted = false;
    }
    sendFrom(0);
}
QString YouTube::transferKey(const QUrl& file) const {
    QFileInfo info(file.toLocalFile());
    const auto key = info.absoluteFilePath().toUtf8() + '\0' + QByteArray::number(info.size()) + ':' +
                     QByteArray::number(info.lastModified().toMSecsSinceEpoch());
    return "youtube-transfer-" +
           QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex());
}
bool YouTube::savedTransfer(const QUrl& file) const {
    return file.isLocalFile() && QSettings().contains(transferKey(file));
}
void YouTube::clearRecord() {
    if (!persisted)
        return;
    try {
        secrets->remove(recordId);
    } catch (const std::exception&) {
    }
    QSettings().remove(recordId);
    persisted = false;
}
void YouTube::restore(const QUrl& file) {
    if (running() || signedIn() || !savedTransfer(file))
        return;
    try {
        recordId = transferKey(file);
        const auto data = QJsonDocument::fromJson(secrets->read(recordId)).object();
        const auto endpoint = QUrl(data["session"].toString());
        if (!uploadEndpoint(endpoint) || data["channel"].toString().isEmpty())
            return finish("Invalid saved session.");
        movie.setFileName(file.toLocalFile());
        const QFileInfo info(movie);
        bytes = info.size();
        modified = info.lastModified().toMSecsSinceEpoch();
        mime = info.suffix().toLower() == "mov" ? "video/quicktime" : "video/mp4";
        channelId = data["channel"].toString();
        audience = data["privacy"].toString();
        session = endpoint;
        persisted = true;
        finish("Session restored. Reselect any attachments and sign in to the same channel.");
    } catch (const std::exception&) {
        finish("Unlock the device credential vault and try again.");
    }
}
void YouTube::resume() {
    if (!resumable() || running() || !signedIn() || account.isEmpty())
        return;
    if (!movie.open(QIODevice::ReadOnly) || movie.size() != bytes ||
        QFileInfo(movie).lastModified().toMSecsSinceEpoch() != modified)
        return finish("Movie changed. Check YouTube Studio before starting a new upload.");
    auto req = request(session, mime, token);
    req.setRawHeader("Content-Range", "bytes */" + QByteArray::number(bytes));
    status = "Checking saved upload…";
    watch(network->put(req, QByteArray()), &YouTube::offsetReceived);
}
void YouTube::offsetReceived(QNetworkReply* reply) {
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 308)
        return uploaded(reply);
    auto range = reply->rawHeader("Range");
    if (range.isEmpty())
        return sendFrom(0);
    auto match = QRegularExpression("^bytes=0-([0-9]+)$").match(QString::fromLatin1(range));
    bool ok = false;
    const auto last = match.captured(1).toLongLong(&ok);
    if (!ok || last >= bytes - 1)
        return finish("Unexpected server offset. Check YouTube Studio.");
    sendFrom(last + 1);
}
void YouTube::sendFrom(qint64 offset) {
    if (!movie.seek(offset))
        return finish("Cannot seek to the remaining video.");
    auto req = request(session, mime, token);
    req.setHeader(QNetworkRequest::ContentLengthHeader, bytes - offset);
    if (offset)
        req.setRawHeader("Content-Range", "bytes " + QByteArray::number(offset) + "-" +
                                              QByteArray::number(bytes - 1) + "/" +
                                              QByteArray::number(bytes));
    req.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
    auto* transfer = network->put(req, &movie);
    connect(transfer, &QNetworkReply::uploadProgress, this,
            [this, transfer, offset](qint64 sent, qint64 total) {
                if (transfer != pending || total <= 0)
                    return;
                status = QString("Uploading · %1%").arg(int(100. * (offset + sent) / bytes));
                emit changed();
            });
    watch(transfer, &YouTube::uploaded);
}
void YouTube::uploaded(QNetworkReply* reply) {
    const auto data = QJsonDocument::fromJson(reply->readAll()).object();
    const auto id = data["id"].toString();
    if (!QRegularExpression("^[a-zA-Z0-9_-]+$").match(id).hasMatch())
        return finish("No video ID returned. Check YouTube Studio before retrying.");
    result = QUrl("https://www.youtube.com/watch?v=" + id);
    movieId = id;
    audience = data["status"].toObject()["privacyStatus"].toString("confirm visibility in Studio");
    clearRecord();
    session.clear();
    sendAttachment();
}
void YouTube::sendAttachment() {
    if (!thumbnail.isEmpty()) {
        auto req = request(QUrl("https://youtube.googleapis.com/upload/youtube/v3/thumbnails/"
                                "set?uploadType=media&videoId=" +
                                movieId),
                           thumbnailType, token);
        status = "Adding thumbnail…";
        watch(network->post(req, thumbnail), &YouTube::attached);
    } else if (!subtitles.isEmpty()) {
        auto boundary = QUuid::createUuid().toByteArray(QUuid::Id128);
        auto req = request(QUrl("https://youtube.googleapis.com/upload/youtube/v3/"
                                "captions?part=snippet&uploadType=multipart"),
                           "multipart/related; boundary=" + boundary, token);
        QJsonObject snippet{{"videoId", movieId},
                            {"language", language},
                            {"name", "Edited subtitles"},
                            {"isDraft", false}};
        QByteArray body =
            "--" + boundary + "\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n" +
            QJsonDocument(QJsonObject{{"snippet", snippet}}).toJson(QJsonDocument::Compact) + "\r\n--" +
            boundary + "\r\nContent-Type: application/octet-stream\r\n\r\n" + subtitles + "\r\n--" +
            boundary + "--\r\n";
        status = "Adding captions…";
        watch(network->post(req, body), &YouTube::attached);
    } else
        finish("Uploaded · " + audience + ". YouTube may still be processing the video.");
}
void YouTube::attached(QNetworkReply*) {
    if (!thumbnail.isEmpty())
        thumbnail.clear();
    else
        subtitles.clear();
    sendAttachment();
}
} // namespace aureon::desktop

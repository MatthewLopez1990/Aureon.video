#include "Checks.hpp"
#include "apps/desktop/YouTube.hpp"
#include "providers/Connections.hpp"
#include <QCoreApplication>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>
#include <QUrlQuery>

using namespace aureon::desktop;
namespace {
class Reply final : public QNetworkReply {
    QByteArray bytes;

  public:
    Reply(QObject* parent, QByteArray data, QString location, int http = 200)
        : QNetworkReply(parent), bytes(data) {
        open(ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, http);
        if (http == 308)
            setRawHeader("Range", "bytes=0-1");
        if (!location.isEmpty())
            setRawHeader("Location", location.toUtf8());
        QTimer::singleShot(0, this, [this] {
            setFinished(true);
            emit finished();
        });
    }
    qint64 readData(char* out, qint64 cap) override {
        if (bytes.isEmpty())
            return -1;
        auto n = std::min(cap, qint64(bytes.size()));
        memcpy(out, bytes.constData(), n);
        bytes.remove(0, n);
        return n;
    }
    void abort() override {}
};
struct Secrets final : aureon::providers::Vault {
    QMap<QString, QByteArray> data;
    void save(const QString& id, const QByteArray& value) override { data[id] = value; }
    QByteArray read(const QString& id) override { return data.value(id); }
    void remove(const QString& id) override { data.remove(id); }
};
struct Network final : QNetworkAccessManager {
    QString session = "https://www.googleapis.com/upload/youtube/v3/videos?upload_id=stub";
    QList<QByteArray> payloads;
    QList<QNetworkRequest> requests;
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& request,
                                 QIODevice* data) override {
        requests << request;
        payloads << (data ? data->readAll() : QByteArray());
        if (op == GetOperation)
            return new Reply(this,
                             R"({"items":[{"id":"mychannel","snippet":{"title":"Test channel"}}]})", {});
        if (op == PutOperation && request.rawHeader("Content-Range") == "bytes */5")
            return new Reply(this, {}, {}, 308);
        if (op == PutOperation && payloads.last() == "movie")
            return new Reply(this, {}, {}, 503);
        if (op == PutOperation)
            return new Reply(this, R"({"id":"abc123","status":{"privacyStatus":"private"}})", {});
        if (request.url().host() == "oauth2.googleapis.com")
            return new Reply(this, R"({"access_token":"mock"})", {});
        return new Reply(this, {}, session);
    }
};
void exercise() {
    QTemporaryFile json, movie(QDir::tempPath() + "/filmXXXXXX.mp4");
    check(json.open() && movie.open(), "Local test files");
    json.write(
        R"({"installed":{"client_id":"test.apps.googleusercontent.com","client_secret":"sample"}})");
    movie.write("movie");
    json.close();
    movie.close();
    Network network;
    auto secrets = std::make_shared<Secrets>();
    QUrl browser;
    YouTube uploader(
        nullptr, &network,
        [&](const QUrl& url) {
            browser = url;
            return true;
        },
        secrets);
    uploader.configure(QUrl::fromLocalFile(json.fileName()));
    QTemporaryFile captions(QDir::tempPath() + "/trackXXXXXX.srt");
    check(captions.open(), "Caption file");
    captions.write("1\n00:00:00,000 --> 00:00:01,000\nMorning\n");
    captions.close();
    uploader.attachments({}, QUrl::fromLocalFile(captions.fileName()), "en");
    uploader.signIn();
    check(!uploader.resumable(), "No orphan upload on sign-in");
    const QUrlQuery query(browser);
    check(query.queryItemValue("code_challenge_method") == "S256" &&
              !query.queryItemValue("state").isEmpty(),
          "PKCE and state");
    auto redirect = QUrl(query.queryItemValue("redirect_uri", QUrl::FullyDecoded));
    QNetworkAccessManager local;
    auto callback = [&](QString state) {
        redirect.setQuery("code=stub&state=" + state);
        auto* response = local.get(QNetworkRequest(redirect));
        check(QTest::qWaitFor([&] { return response->isFinished(); }, 2000), "Local callback");
    };
    callback("wrong");
    check(network.requests.empty(), "Reject mismatched OAuth state");
    callback(query.queryItemValue("state"));
    check(QTest::qWaitFor([&] { return uploader.signedIn() && !uploader.running(); }, 2000) &&
              network.requests.size() == 2 && uploader.channel() == "Test channel",
          "Sign-in alone sends no movie");
    auto publish = [&](QString privacy) {
        uploader.publish(QUrl::fromLocalFile(movie.fileName()), "Dawn", "Morning", privacy, false, true);
        check(QTest::qWaitFor([&] { return !uploader.running(); }, 2000), "Upload finished");
    };
    publish("invalid");
    check(network.requests.size() == 2, "Never default to public");
    auto session = network.session;
    network.session = "https://example.org/upload";
    publish("private");
    check(network.requests.size() == 3 && uploader.video().isEmpty(),
          "Never forward a movie outside Google");
    network.session = session;
    publish("private");
    check(uploader.resumable() && network.payloads.last() == "movie", "Preserve interrupted session");
    publish("private");
    check(network.requests.size() == 5, "No second creation while upload pending");
    check(!secrets->data.empty() && !secrets->data.first().contains("mock"),
          "Save session without access token");
    uploader.cancel();
    QTemporaryFile image;
    check(image.open(), "Sample thumbnail");
    image.write(QByteArray::fromHex("89504e470d0a1a0a"));
    image.close();
    uploader.restore(QUrl::fromLocalFile(movie.fileName()));
    check(uploader.resumable() && !uploader.signedIn(), "Recover interrupted upload with fresh consent");
    uploader.attachments(QUrl::fromLocalFile(image.fileName()), QUrl::fromLocalFile(captions.fileName()),
                         "en");
    uploader.signIn();
    const QUrlQuery again(browser);
    redirect = QUrl(again.queryItemValue("redirect_uri", QUrl::FullyDecoded));
    callback(again.queryItemValue("state"));
    check(QTest::qWaitFor([&] { return uploader.signedIn() && !uploader.running(); }, 2000),
          "Reauthorize same channel");
    // The thumbnail can still change after sign-in, and a large one is made to fit.
    QImage busy(2400, 1350, QImage::Format_RGB32);
    auto random = QRandomGenerator(3);
    for (int y = 0; y < busy.height(); ++y)
        for (int x = 0; x < busy.width(); ++x)
            busy.setPixel(x, y, random.generate());
    QTemporaryDir pictures;
    check(busy.save(pictures.filePath("large.png")), "Large thumbnail");
    uploader.attachments(QUrl::fromLocalFile(pictures.filePath("large.png")),
                         QUrl::fromLocalFile(captions.fileName()), "en");
    check(uploader.message().isEmpty() && uploader.signedIn() && uploader.canAddCaptions(),
          "Change the thumbnail while signed in");
    uploader.resume();
    check(QTest::qWaitFor([&] { return !uploader.running(); }, 2000), "Resume completes");
    check(
        network.requests.size() == 11 && network.requests[9].url().path().endsWith("/thumbnails/set") &&
            network.requests[9].rawHeader("Content-Type") == "image/jpeg" &&
            network.payloads[9].size() <= 2 * 1024 * 1024 &&
            network.payloads[8] == "vie" && secrets->data.empty() &&
            network.requests[8].rawHeader("Content-Range") == "bytes 2-4/5" &&
            network.payloads[3].contains("\"privacyStatus\":\"private\"") &&
            network.payloads[3].contains("\"containsSyntheticMedia\":true") &&
            network.requests[8].rawHeader("Authorization") == "Bearer mock" &&
            network.payloads.last().contains("Morning") && network.payloads.last().contains("abc123") &&
            uploader.video().toString().endsWith("abc123"),
        "Resume verified offset and attach subtitles once");
    uploader.cancel();
    check(!uploader.signedIn(), "Drop credentials when dismissed");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    app.setOrganizationName("AureonTest");
    return runTests(exercise);
}

#include "Remote.hpp"
#include "media/Codec.hpp"
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace aureon::providers {
namespace {
int delayOf(QNetworkReply* reply) {
    auto value = reply->rawHeader("Retry-After");
    bool ok = false;
    int seconds = value.toInt(&ok);
    if (!ok) {
        const auto date = QDateTime::fromString(QString::fromLatin1(value), Qt::RFC2822Date);
        if (date.isValid())
            seconds = int(qBound<qint64>(0LL, QDateTime::currentDateTimeUtc().secsTo(date), 86400LL));
    }
    return qBound(0, seconds, 86400);
}
// A model on this Mac can need minutes to load before its first byte.
QNetworkRequest outgoing(const Packet& input, int patience) {
    QNetworkRequest req(input.url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    req.setTransferTimeout(patience);
    if (!input.authorization.isEmpty())
        req.setRawHeader("Authorization", input.authorization);
    if (!input.body.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, input.mime);
    if (!input.runwayVersion.isEmpty())
        req.setRawHeader("X-Runway-Version", input.runwayVersion);
    if (input.falRetention) {
        req.setRawHeader("X-Fal-Store-IO", "0");
        req.setRawHeader("X-Fal-Object-Lifecycle-Preference",
                         R"({"expiration_duration_seconds":86400})");
    }
    return req;
}
} // namespace
Wire network(Gate allowed) {
    return [allowed](const Packet& input, const media::Work& work) {
        media::ensure(allowed->load(), "You are offline. Enable connections to continue.");
        work.check();
        const bool loopback = input.url.scheme() == "http" && input.url.host() == "127.0.0.1" &&
                              input.url.port() == 11434 && input.url.path() == "/api/chat" &&
                              input.authorization.isEmpty();
        media::ensure(input.url.scheme() == "https" || loopback, "Use a secure connection.");
        QNetworkAccessManager client;
        auto* reply = client.sendCustomRequest(outgoing(input, loopback ? 240000 : 60000), input.method,
                                               input.body);
        reply->setReadBufferSize(512 * 1024);
        QEventLoop loop;
        QTimer timer;
        QElapsedTimer duration;
        duration.start();
        QByteArray received;
        bool tooLarge = false;
        auto collect = [&] {
            const auto size = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (size > input.maximum || reply->bytesAvailable() > input.maximum - received.size()) {
                tooLarge = true;
                reply->abort();
                return;
            }
            if (reply->isReadable())
                received += reply->readAll();
        };
        QObject::connect(reply, &QNetworkReply::readyRead, &loop, collect);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            if (work.cancelled->load() || !allowed->load() ||
                duration.elapsed() > (loopback ? 240000 : 180000))
                reply->abort();
        });
        timer.start(50);
        if (!reply->isFinished())
            loop.exec();
        if (!tooLarge)
            collect();
        auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError && status < 400)
            status = 0;
        if (tooLarge)
            status = 0;
        return Reply{status, std::move(received), delayOf(reply)};
    };
}
} // namespace aureon::providers

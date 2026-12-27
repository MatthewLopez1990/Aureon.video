#pragma once
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTimer>
#include <functional>
#include <memory>
namespace aureon::providers {
class Vault;
}

namespace aureon::desktop {
class YouTube : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool resumable READ resumable NOTIFY changed)
    Q_PROPERTY(QString channel READ channel NOTIFY changed)
    Q_PROPERTY(QString visibility READ visibility NOTIFY changed)
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    Q_PROPERTY(bool canAddCaptions READ canAddCaptions NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QUrl video READ video NOTIFY changed)
  public:
    using Browser = std::function<bool(const QUrl&)>;
    explicit YouTube(QObject* parent = nullptr, QNetworkAccessManager* transport = nullptr,
                     Browser open = {}, std::shared_ptr<providers::Vault> vault = {});
    bool resumable() const { return !session.isEmpty() && result.isEmpty(); }
    QString channel() const { return account; }
    QString visibility() const { return audience; }
    Q_INVOKABLE void resume();
    Q_INVOKABLE void restore(const QUrl& file);
    Q_INVOKABLE bool savedTransfer(const QUrl& file) const;
    // The thumbnail can change until the upload starts. Captions need their permission at sign-in.
    Q_INVOKABLE void attachments(const QUrl& thumbnail, const QUrl& subtitles, const QString& language);
    bool canAddCaptions() const { return !signedIn() || captionAccess; }
    bool configured() const { return !client.isEmpty(); }
    bool signedIn() const { return !token.isEmpty(); }
    bool running() const { return server.isListening() || pending; }
    QString message() const { return status; }
    QUrl video() const { return result; }
    Q_INVOKABLE void configure(const QUrl& json);
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void publish(const QUrl& file, QString title, QString description, QString privacy,
                             bool kids, bool synthetic);
  signals:
    void changed();

  private:
    using Handler = void (YouTube::*)(QNetworkReply*);
    void receive(QTcpSocket*);
    void exchange(const QString& code);
    void authenticated(QNetworkReply*);
    void identified(QNetworkReply*);
    void offsetReceived(QNetworkReply*);
    void sendFrom(qint64 offset);
    void attached(QNetworkReply*);
    void sendAttachment();
    QUrl session;
    std::shared_ptr<providers::Vault> secrets;
    bool persisted = false, captionAccess = false;
    QString recordId;
    QString transferKey(const QUrl&) const;
    void clearRecord();
    QString account, audience, channelId, movieId, language;
    QByteArray thumbnail, subtitles, thumbnailType;
    qint64 bytes = 0, modified = 0;
    void stream(QNetworkReply*);
    void uploaded(QNetworkReply*);
    void watch(QNetworkReply*, Handler);
    void finish(QString);
    QNetworkAccessManager* network;
    Browser browser;
    QTcpServer server;
    QTimer timeout;
    QNetworkReply* pending = nullptr;
    QString client, secret, redirect, state, verifier, status;
    QByteArray token, mime;
    QUrl result;
    QFile movie;
};
} // namespace aureon::desktop

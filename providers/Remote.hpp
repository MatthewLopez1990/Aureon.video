#pragma once
#include "Jobs.hpp"
#include <QUrl>

namespace aureon::providers {
using Gate = std::shared_ptr<std::atomic_bool>;
struct Connection {
    Service service;
    QString name;
    QUrl host;
    QString identity;
    QString binding() const;
};
bool validHost(const QUrl& url);
struct Packet {
    QUrl url;
    QByteArray method;
    QByteArray authorization;
    QByteArray body;
    QByteArray mime = "application/json";
    qint64 maximum = 2 * 1024 * 1024;
    bool falRetention = false;
    QByteArray runwayVersion = {};
};
struct Reply {
    int status = 0;
    QByteArray body;
    int retryAfter = 0;
};
using Wire = std::function<Reply(const Packet&, const media::Work&)>;
Wire network(Gate allowed);

enum class Event { Queued, Running, Complete, Cancelled, Failed, Retry, Uncertain, Paused };
struct Update {
    Event kind;
    QString remote = {};
    QUrl url = {};
    QString message = {};
    int delay = 0;
};
class Remote {
  public:
    Remote(Connection connection, QByteArray credential, Gate allowed, Wire http);
    void checkAccount(const media::Work& work) const;
    Update submit(const Workload& input, const media::Work& work) const;
    Update inspect(const Workload& input, const media::Work& work) const;
    Update cancel(const Workload& input, const media::Work& work) const;
    Result download(const Workload& input, const QUrl& result, const media::Engine& engine,
                    const media::Work& work) const;

  private:
    void verify(const Job&) const;
    Packet request(const QString& path, QByteArray method, const QJsonObject& json = {}) const;
    QString upload(const QByteArray& normalized, const media::Work&) const;
    QString upload(const QByteArray& bytes, const QByteArray& contentType, const QString& fileName,
                   const media::Work&) const;
    QString path(const Job& job) const;
    Reply send(const Packet&, const media::Work&) const;
    bool fal() const { return account.service == Service::Fal; }
    Connection account;
    QByteArray auth;
    Gate gate;
    Wire exchange;
};
} // namespace aureon::providers

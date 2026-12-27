#pragma once
#include "Subscriptions.hpp"
#include <QSettings>

namespace aureon::providers {
class Vault {
  public:
    virtual ~Vault() = default;
    virtual void save(const QString& identity, const QByteArray& secret) = 0;
    virtual QByteArray read(const QString& identity) = 0;
    virtual void remove(const QString& identity) = 0;
};
std::shared_ptr<Vault> platformVault();
struct Runtime {
    Gate gate = std::make_shared<std::atomic_bool>(false);
    Wire wire = network(gate);
    std::shared_ptr<Vault> vault = platformVault();
    SdkClients clients = SdkClients::installed();
};
class Connections {
  public:
    explicit Connections(QSettings&);
    QVariantList list() const;
    Connection get(Service service, const QString& name = {}) const;
    Connection prepare(const QString& type, const QString& name, const QString& host) const;
    void remember(const Connection&);
    void select(Service, const QString& name);
    void forget(Service, const QString& name);
    bool connected(Service) const;
    static Service parse(const QString& provider);

  private:
    QSettings& settings;
    QList<Connection> entries;
    void write();
};
} // namespace aureon::providers

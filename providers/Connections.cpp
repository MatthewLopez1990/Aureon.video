#include "Connections.hpp"
#include "media/Codec.hpp"
#include <QRegularExpression>
#include <QUuid>

namespace aureon::providers {
namespace {
QString key(Service service) {
    return "connection/active/" + QString::number(int(service));
}
} // namespace
Service Connections::parse(const QString& provider) {
    for (const auto& item : videoServices())
        if (item.id == provider)
            return item.service;
    throw std::invalid_argument("Choose a supported video service.");
}
Connections::Connections(QSettings& preferences) : settings(preferences) {
    for (const auto& value : settings.value("connection/accounts").toList()) {
        auto map = value.toMap();
        auto type = Service(map["service"].toInt());
        const auto* provider = videoService(type);
        if (!provider)
            continue;
        auto id = map["identity"].toString();
        auto host = map["host"].toUrl();
        if (!QUuid(id).isNull() && validHost(host) &&
            (provider->origin.isEmpty() || host == QUrl(provider->origin)))
            entries.append({type, map["name"].toString(), host, id});
    }
}
QVariantList Connections::list() const {
    QVariantList result;
    for (const auto& item : entries)
        result.append(
            QVariantMap{{"provider", videoService(item.service)->id},
                        {"service", serviceName(item.service)},
                        {"name", item.name},
                        {"server", item.host.toString()},
                        {"active", settings.value(key(item.service)).toString() == item.name}});
    return result;
}
void Connections::write() {
    QVariantList values;
    for (const auto& c : entries)
        values.append(QVariantMap{
            {"name", c.name}, {"host", c.host}, {"service", int(c.service)}, {"identity", c.identity}});
    settings.setValue("connection/accounts", values);
    settings.sync();
    media::ensure(settings.status() == QSettings::NoError, "Unable to save connection settings.");
}
bool Connections::connected(Service service) const {
    for (const auto& entry : entries)
        if (entry.service == service && settings.value(key(service)).toString() == entry.name)
            return true;
    return false;
}
Connection Connections::get(Service service, const QString& name) const {
    const auto selected = name.isEmpty() ? settings.value(key(service)).toString() : name;
    for (const auto& item : entries)
        if (item.service == service && item.name == selected)
            return item;
    throw std::invalid_argument("Choose a saved account in Connections first.");
}
Connection Connections::prepare(const QString& type, const QString& name, const QString& host) const {
    auto service = parse(type);
    static const QRegularExpression label("\\A[\\p{L}0-9 _.-]{1,40}\\z");
    media::ensure(!name.trimmed().isEmpty() && label.match(name).hasMatch(),
                  "Choose a short account label using letters, numbers or spaces.");
    const auto& origin = videoService(service)->origin;
    const auto address = QUrl(origin.isEmpty() ? host.trimmed() : origin, QUrl::StrictMode);
    media::ensure(validHost(address),
                  "Enter only your own HTTPS broker origin, without a path or credentials.");
    for (auto& c : entries)
        if (c.service == service && c.name == name.trimmed())
            throw std::runtime_error("That account label is already used. Choose another label or "
                                     "disconnect the old one first.");
    return {service, name.trimmed(), address, creative::fresh()};
}
void Connections::remember(const Connection& item) {
    entries.append(item);
    select(item.service, item.name);
    write();
}
void Connections::select(Service service, const QString& name) {
    auto item = get(service, name);
    settings.setValue(key(service), item.name);
}
void Connections::forget(Service service, const QString& name) {
    entries.removeIf(
        [&](const Connection& entry) { return entry.name == name && service == entry.service; });
    if (settings.value(key(service)).toString() == name)
        settings.remove(key(service));
    write();
}
} // namespace aureon::providers

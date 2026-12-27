#pragma once
#include "Routes.hpp"

namespace aureon::providers {
bool validFalEndpoint(const QString& endpoint);
const Route* liveFalRoute(const QString& id);
QString liveFalId(const QString& endpoint, Task task, const QJsonObject& fields);
QString falInputIssue(const QJsonObject& fields);
QJsonObject falInput(const Request&, const QStringList& images);
QJsonObject falInputSchema(const QJsonObject& openapi);
QJsonObject falDefaults(const QJsonObject& schema, const QString& category);
} // namespace aureon::providers

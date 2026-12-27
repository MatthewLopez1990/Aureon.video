#include "FalCatalog.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <map>
#include <mutex>

namespace aureon::providers {
bool validFalEndpoint(const QString& endpoint) {
    static const QRegularExpression path(
        R"(\A[A-Za-z0-9_-][A-Za-z0-9._-]*(?:/[A-Za-z0-9_-][A-Za-z0-9._-]*)+\z)");
    return endpoint.size() <= 250 && path.match(endpoint).hasMatch();
}

// Route IDs are self-contained so a queued request can resume after a restart.
// Only the input template belongs to the request. It never controls the host.
const Route* liveFalRoute(const QString& id) {
    if (!id.startsWith("fal.live."))
        return nullptr;
    const auto endpoint = id.section('/', 1);
    const auto prefix = id.section('/', 0, 0);
    static const QRegularExpression kind(R"(\Afal\.live\.(video|image)\.(plain|start|refs)\z)");
    const auto match = kind.match(prefix);
    if (!match.hasMatch() || !validFalEndpoint(endpoint))
        return nullptr;
    static std::mutex lock;
    static std::map<QString, Route> routes;
    std::lock_guard guard(lock);
    if (const auto it = routes.find(id); it != routes.end())
        return &it->second;
    const bool video = match.captured(1) == "video";
    const auto mode = match.captured(2);
    const int count = mode == "plain" ? 0 : mode == "start" ? 1 : 16;
    const auto reference = !count                ? ReferenceMode::None
                           : count == 1 && video ? ReferenceMode::StartFrame
                                                 : ReferenceMode::References;
    Route r{id,
            endpoint.left(160),
            endpoint,
            Service::Fal,
            video ? Task::Motion : Task::Image,
            count ? 1 : 0,
            count,
            video ? 1 : 0,
            video ? 30 : 0,
            -1,
            "request",
            "fal catalog • model settings",
            1,
            -1,
            3500,
            {},
            reference};
    return &routes.emplace(id, std::move(r)).first->second;
}
namespace {
// Inspect values only. A JSON key or escaped fragment must never trigger an upload.
bool includesField(const QJsonValue& value, const QString& token) {
    if (value.isObject()) {
        const auto obj = value.toObject();
        for (const QJsonValue part : obj)
            if (includesField(part, token))
                return true;
    } else if (value.isArray()) {
        for (const QJsonValue part : value.toArray())
            if (includesField(part, token))
                return true;
    }
    return value == token;
}
} // namespace
QString liveFalId(const QString& endpoint, Task task, const QJsonObject& fields) {
    const auto mode = includesField(fields, "$images")  ? "refs"
                      : includesField(fields, "$image") ? "start"
                                                        : "plain";
    return QString("fal.live.%1.%2/%3").arg(task == Task::Motion ? "video" : "image", mode, endpoint);
}
QString falInputIssue(const QJsonObject& fields) {
    if (fields.isEmpty() || QJsonDocument(fields).toJson(QJsonDocument::Compact).size() > 16384)
        return "Enter a JSON object of model inputs up to 16 KB.";
    for (const auto& key : {"num_images", "num_videos", "num_outputs", "batch_size"})
        if (fields.contains(key) && fields.value(key) != 1)
            return "Request one output at a time.";
    if (fields.value("sync_mode").toBool())
        return "Disable sync_mode so Aureon can download the result.";
    return {};
}
namespace {
QJsonValue fill(const QJsonValue& v, const Request& q, const QStringList& images) {
    if (v.isArray()) {
        QJsonArray result;
        for (const QJsonValue item : v.toArray())
            result.append(fill(item, q, images));
        return result;
    }
    if (v.isObject()) {
        auto result = v.toObject();
        for (auto it = result.begin(); it != result.end(); ++it)
            it.value() = fill(it.value(), q, images);
        return result;
    }
    if (v == "$prompt")
        return q.prompt;
    if (v == "$image")
        return images.value(0);
    if (v == "$images")
        return QJsonArray::fromStringList(images);
    if (v == "$seconds")
        return q.seconds;
    if (v == "$ratio")
        return q.effectiveAspectRatio();
    return v;
}
} // namespace
QJsonObject falInput(const Request& q, const QStringList& images) {
    return fill(QJsonDocument::fromJson(q.model.toUtf8()).object(), q, images).toObject();
}
QJsonObject falInputSchema(const QJsonObject& api) {
    const auto paths = api["paths"].toObject();
    for (auto it = paths.begin(); it != paths.end(); ++it) {
        const auto schema = it.value()
                                .toObject()
                                .value("post")["requestBody"]["content"]["application/json"]["schema"]
                                .toObject();
        if (schema.contains("properties"))
            return schema;
        const auto ref = schema["$ref"].toString();
        if (ref.startsWith("#/components/schemas/"))
            return api["components"]["schemas"][ref.section('/', -1)].toObject();
    }
    return {};
}
QJsonObject falDefaults(const QJsonObject& schema, const QString& category) {
    const auto props = schema["properties"].toObject();
    QJsonObject result;
    if (props.contains("prompt"))
        result["prompt"] = "$prompt";
    if (category.startsWith("image-")) {
        for (const auto& key : {"image_url", "start_image_url", "image_urls", "reference_image_urls",
                                "first_frame_url", "input_image_url", "reference_image_url"}) {
            if (props.contains(key)) {
                result[key] = QString(key).endsWith("urls") ? "$images" : "$image";
                break;
            }
        }
    }
    if (category.endsWith("-video") && props.contains("duration")) {
        const auto duration = props["duration"].toObject();
        if (duration.contains("default"))
            result["duration"] = duration["default"];
        else if (duration["type"] == "integer")
            result["duration"] = "$seconds";
    }
    for (const auto& key : {"num_images", "num_videos", "num_outputs", "batch_size"})
        if (props.contains(key))
            result[key] = 1;
    for (const QJsonValue item : schema["required"].toArray()) {
        const auto key = item.toString();
        if (!result.contains(key))
            result[key] = props[key].toObject().value("default").isUndefined()
                              ? QJsonValue(QJsonValue::Null)
                              : props[key].toObject().value("default");
    }
    return result;
}
} // namespace aureon::providers

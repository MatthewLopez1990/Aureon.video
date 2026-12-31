#include "Remote.hpp"
#include "FalCatalog.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUuid>

namespace aureon::providers {
namespace {
using media::ensure;
using Object = QJsonObject;
QByteArray json(const Object& object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}
Object data(const Reply& reply) {
    return QJsonDocument::fromJson(reply.body).object();
}
bool receipt(const QString& id) {
    static const QRegularExpression safe("\\A[A-Za-z0-9_-]{1,128}\\z");
    return safe.match(id).hasMatch();
}
bool https(const QUrl& url) {
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() &&
           url.userInfo().isEmpty() && !url.hasFragment() && url.port(443) == 443;
}
bool mediaHost(Service service, const QString& host) {
    auto matches = [&](const QString& root) { return host == root || host.endsWith("." + root); };
    switch (service) {
    case Service::Runway:
        return matches("cloudfront.net") || matches("runwayml.com") || matches("runway.com");
    case Service::Replicate:
        return matches("replicate.delivery");
    case Service::Luma:
        return matches("cdn-luma.com") || matches("lumalabs.ai");
    case Service::Grok:
        return host == "vidgen.x.ai" || host == "vidgen.grok.com";
    case Service::WaveSpeed:
        return matches("wavespeed.ai") || matches("wavespeed.media") || matches("cloudfront.net");
    default:
        return false;
    }
}
bool trustedFile(const QUrl& url, Service service) {
    if (!https(url))
        return false;
    const auto host = url.host().toLower();
    if (service != Service::Fal && service != Service::Higgsfield)
        return mediaHost(service, host);
    for (const auto& allowed : QStringList{"fal.media", "fal.ai", "higgsfield.ai", "higgsfield.net",
                                           "higgsfield-media.net", "cloudfront.net", "amazonaws.com",
                                           "storage.googleapis.com", "r2.cloudflarestorage.com"})
        if (host == allowed || host.endsWith("." + allowed))
            return true;
    return false;
}
bool success(int status) {
    return status >= 200 && status < 300;
}
QList<QByteArray> inputs(const Workload& input, const media::Work& work) {
    QList<QByteArray> images;
    qint64 total = 0;
    for (const auto& ref : input.job.request.references) {
        work.check();
        QFile file(creative::referencePath(input.folder, ref.digest));
        ensure(file.open(QIODevice::ReadOnly) && file.size() > 0 && file.size() <= 8 * 1024 * 1024,
               "Choose a readable approved reference up to 8 MiB.");
        auto bytes = file.readAll();
        total += bytes.size();
        ensure(total <= 24 * 1024 * 1024, "Use at most 24 MiB of reference images.");
        ensure(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() ==
                   ref.digest.toLatin1(),
               "A reference changed. Re-import and review it before sending.");
        auto picture = QImage::fromData(bytes, "PNG");
        ensure(!picture.isNull() && picture.width() <= 2048 && picture.height() <= 2048,
               "Invalid reference image.");
        const auto& model = route(input.job.request.route);
        if (model.endpoint.startsWith("fal-ai/kling-video/")) {
            auto ratio = picture.width() / double(picture.height());
            ensure(picture.width() >= 300 && picture.height() >= 300 && ratio >= .4 && ratio <= 2.5,
                   "Kling needs an image at least 300 pixels on each side with an aspect ratio from 0.4 "
                   "to 2.5.");
        }
        if (model.apiModel == "h3_max")
            ensure(picture.width() >= 256 && picture.height() >= 256,
                   "MiniMax needs an image at least 256 pixels on each side.");
        images.append(std::move(bytes));
    }
    return images;
}
QString inlineImage(const QByteArray& png, qsizetype maxBytes) {
    const auto uri = "data:image/png;base64," + png.toBase64();
    if (uri.size() <= maxBytes)
        return QString::fromLatin1(uri);
    // The PNG was validated against its pinned digest. Only resize a temporary
    // derivative, never change the selected frame in the project's Assets folder.
    auto frame = QImage::fromData(png, "PNG");
    while (!frame.isNull()) {
        QBuffer buffer;
        ensure(buffer.open(QIODevice::WriteOnly) && frame.save(&buffer, "JPEG", 90),
               "Could not encode this image for the model.");
        const auto encoded = "data:image/jpeg;base64," + buffer.data().toBase64();
        if (encoded.size() <= maxBytes)
            return QString::fromLatin1(encoded);
        const int edge = std::max(frame.width(), frame.height()) * 3 / 4;
        if (edge < 256)
            break;
        frame = frame.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    throw std::invalid_argument("Choose a smaller image for this provider.");
}
Object runwayBody(const Route& r, const Request& q, const QList<QByteArray>& refs) {
    Object video{{"model", r.apiModel}, {"promptText", q.prompt}, {"duration", q.seconds}};
    if (r.apiModel == "h3_max") {
        video["resolution"] = "480p";
        video["promptExpansionMode"] = "disabled";
    } else
        video["ratio"] = creative::aspectSpec(q.effectiveAspectRatio()).runwayRatio;
    if (r.audioToggle())
        video["audio"] = q.nativeAudio;
    if (!refs.empty())
        video["promptImage"] = inlineImage(refs.first(), 5'000'000);
    if (q.seed)
        video["seed"] = q.seed;
    return video;
}
bool fixedCamera(const QString& prompt) {
    // A model-wide lock cannot describe a shot that starts still and moves later.
    // Honor unambiguous instructions only. Everything else stays in the original prose.
    static const QRegularExpression locked(
        R"((?:^|[.!?\n])\s*(?:locked(?:[- ]off)? camera|static (?:shot|camera)|fixed camera|no camera movement|camera (?:stays|remains|is) (?:fixed|still|locked))\s*(?:[.!?;:]|$))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression moving(
        R"(\b(?<!no )(?<!not )(?<!without )(?:camera (?:moves?|pans?|tilts?|zooms?|tracks?|orbits?|follows?|lifts?|turns?|pulls?|pushes|glides?)|(?:pan|tilt|zoom|dolly|orbit|track) (?:in|out|up|down|left|right|around|toward|away|forward|back|past)|(?:handheld|moving|tracking|panning|tilting|orbiting) (?:camera|shot))\b)",
        QRegularExpression::CaseInsensitiveOption);
    return locked.match(prompt).hasMatch() && !moving.match(prompt).hasMatch();
}
Object seedanceBody(const Route& r, const Request& q, const QList<QByteArray>& refs) {
    const bool pro = r.endpoint.endsWith("/seedance-1-pro/predictions");
    Object input{{"prompt", q.prompt}, {"resolution", pro ? "1080p" : "720p"}, {"duration", q.seconds}};
    if (q.seed)
        input["seed"] = q.seed;
    if (fixedCamera(q.prompt))
        input["camera_fixed"] = true;
    if (r.maxRefs == 1)
        input["image"] = inlineImage(refs.first(), 256'000);
    else {
        input["aspect_ratio"] = q.effectiveAspectRatio();
        if (r.maxRefs > 1) {
            QJsonArray images;
            for (const auto& picture : refs)
                images.append(inlineImage(picture, 256'000));
            input["reference_images"] = images;
        }
    }
    return {{"input", input}};
}
Object videoBody(const Request& q, const QList<QByteArray>& refs) {
    const auto& r = route(q.route);
    const auto ratio = q.effectiveAspectRatio();
    Object body{
        {"prompt", q.prompt}, {"resolution", "720p"}, {"aspect_ratio", ratio}, {"duration", q.seconds}};
    switch (r.service) {
    case Service::Runway:
        return runwayBody(r, q, refs);
    case Service::Replicate:
        return seedanceBody(r, q, refs);
    case Service::Luma:
        body["duration"] = QString::number(q.seconds) + "s";
        body["model"] = q.route == "luma.flash" ? "ray-flash-2" : "ray-2";
        return body;
    case Service::Grok:
        body["model"] = r.apiModel;
        if (r.audioToggle())
            body["generate_audio"] = q.nativeAudio;
        return body;
    case Service::WaveSpeed:
        return {{"size", creative::aspectSpec(ratio).waveSpeed},
                {"prompt", q.prompt},
                {"duration", q.seconds}};
    default:
        throw std::invalid_argument("Choose a supported video model.");
    }
}
Object payload(Service service, const Reply& reply) {
    const auto obj = data(reply);
    if (service == Service::WaveSpeed && obj.contains("data"))
        return obj["data"].toObject();
    return obj;
}
QString receiptField(Service service) {
    if (service == Service::Fal || service == Service::Higgsfield || service == Service::Grok)
        return "request_id";
    return "id";
}
QString videoLocation(Service service, const Object& obj) {
    switch (service) {
    case Service::Runway:
        return obj["output"].toArray().at(0).toString();
    case Service::Replicate:
        return obj["output"].toString();
    case Service::Luma:
        return obj["assets"].toObject()["video"].toString();
    case Service::WaveSpeed:
        return obj["outputs"].toArray().at(0).toString();
    default:
        return obj["video"].toObject()["url"].toString();
    }
}
QJsonValue fluxImageSize(const QString& aspectRatio) {
    if (aspectRatio.isEmpty() || aspectRatio == "1:1")
        return "square_hd";
    if (aspectRatio == "21:9")
        return Object{{"width", 1344}, {"height", 576}};
    return creative::aspectSpec(aspectRatio).fluxSize;
}
Object wanBody(const Request& q, const QStringList& images) {
    const bool draft = q.route.startsWith("fal.wan3");
    const auto ratio = q.effectiveAspectRatio();
    Object body{{"prompt", q.prompt},
                {"duration", q.seconds},
                {"seed", q.seed},
                {"resolution", draft                               ? "480p"
                               : q.route == "fal.wan-reference-hd" ? "1080p"
                                                                   : "720p"}};
    if (draft)
        body["audio"] = q.nativeAudio;
    if (q.route == "fal.wan-reference" || q.route == "fal.wan-reference-hd") {
        body["multi_shots"] = false;
        body["aspect_ratio"] = ratio;
        body["reference_image_urls"] = QJsonArray::fromStringList(images);
    } else {
        body["enable_prompt_expansion"] = false;
        if (images.empty())
            body["aspect_ratio"] = ratio;
        else
            body[draft ? "start_image_url" : "image_url"] = images.first();
    }
    return body;
}
Object falImage(const Request& q, const QStringList& images) {
    Object body{{"prompt", q.prompt}, {"output_format", "png"}};
    if (!images.empty())
        body["image_urls"] = QJsonArray::fromStringList(images);
    if (q.route.startsWith("fal.nano")) {
        body["aspect_ratio"] = q.effectiveAspectRatio();
        body["limit_generations"] = true;
        if (q.route != "fal.nano" && q.route != "fal.nano-edit")
            body["resolution"] = "1K";
    } else {
        const auto ratio = q.route == "fal.flux" ? q.aspectRatio : q.effectiveAspectRatio();
        body["image_size"] = fluxImageSize(ratio);
        if (q.route == "fal.flux2-pro" || q.route == "fal.flux2-max") {
            // Pin dimensions to the quoted first megapixel and multiples of 16.
            if (ratio != "21:9") {
                const auto size =
                    ratio == "1:1" ? QSize(992, 992) : creative::aspectSpec(ratio).frame720;
                body["image_size"] = Object{{"width", size.width()}, {"height", size.height()}};
            }
            return body;
        }
    }
    body["num_images"] = 1;
    return body;
}
Object falBody(const Request& q, const QStringList& images) {
    if (liveFalRoute(q.route))
        return falInput(q, images);
    if (q.route == "fal.sfx")
        return {{"text", q.prompt}, {"duration_seconds", q.seconds}, {"output_format", "mp3_44100_128"}};
    if (route(q.route).task == Task::Score)
        return {{"composition_plan", QJsonDocument::fromJson(q.model.toUtf8()).object()["plan"]}, {"output_format", "mp3_48000_192"}};
    if (route(q.route).task == Task::Voice) {
        Object body{{"text", q.prompt}, {"seed", q.seed}};
        if (q.route == "fal.voices") {
            body["voice"] = QJsonDocument::fromJson(q.model.toUtf8()).object()["voice"];
            body["output_format"] = "mp3_44100_192";
        } else {
            body["audio_url"] = images.first();
            body["high_quality_audio"] = true;
        }
        return body;
    }
    if (route(q.route).task == Task::Image)
        return falImage(q, images);
    if (q.route.startsWith("fal.veo") || q.route.startsWith("fal.muse2")) {
        Object body{{"prompt", q.prompt},
                    {"aspect_ratio", q.effectiveAspectRatio()},
                    {"duration", q.seconds},
                    {"resolution", "720p"}};
        if (q.route.startsWith("fal.veo")) {
            body["duration"] = QString::number(q.seconds) + "s";
            body["generate_audio"] = q.nativeAudio;
        }
        if (!images.empty())
            body["image_url"] = images.first();
        return body;
    }
    if (q.route == "fal.kling4" || q.route == "fal.kling4-start") {
        Object body{
            {"prompt", q.prompt}, {"duration", q.seconds}, {"resolution", "1080p"}, {"hdr", false}};
        if (images.empty())
            body["aspect_ratio"] = q.effectiveAspectRatio();
        else
            body["start_image_url"] = images.first();
        return body;
    }
    if (q.route == "fal.kling4-reference")
        return {{"prompt", q.prompt},
                {"duration", q.seconds},
                {"resolution", "1080p"},
                {"hdr", false},
                {"image_urls", QJsonArray::fromStringList(images)},
                {"aspect_ratio", q.effectiveAspectRatio()}};
    if (q.route.startsWith("fal.wan"))
        return wanBody(q, images);
    Object body{{"prompt", q.prompt}, {"generate_audio", q.nativeAudio}};
    const bool ltx = q.route.startsWith("fal.ltx");
    if (ltx) {
        body["duration"] = q.seconds;
        body["fps"] = 25;
        body["resolution"] = "1080p";
    } else
        body["duration"] = QString::number(q.seconds);
    if (!images.empty())
        body[ltx ? "image_url" : "start_image_url"] = images.first();
    body["aspect_ratio"] = q.effectiveAspectRatio();
    return body;
}
// Models that take a shot and give a shot back.
Object footageBody(const Request& q, const QString& video) {
    Object body{{"prompt", q.prompt}, {"video_url", video}, {"resolution", "720p"}};
    if (route(q.route).referenceMode == ReferenceMode::VideoContinue) {
        body["duration"] = q.seconds;
        body["aspect_ratio"] = q.effectiveAspectRatio();
    } else if (q.route.startsWith("fal.kling4-edit")) {
        // The original sound stays on the timeline, so only the picture is wanted back.
        body["keep_audio"] = false;
        body["hdr"] = false;
        if (q.route == "fal.kling4-edit-hd")
            body["resolution"] = "1080p";
    }
    return body;
}
// A shot or a voice that was prepared for one request and named by its digest.
QByteArray staged(const Workload& input, const QString& field, const QString& suffix) {
    const auto meta = QJsonDocument::fromJson(input.job.request.model.toUtf8()).object();
    const auto digest = meta[field].toString();
    ensure(creative::validDigest(digest), "Prepare this " + field + " again before sending it.");
    QFile file(input.folder + "/Assets/" + digest + suffix);
    ensure(file.open(QIODevice::ReadOnly) && file.size() > 0 && file.size() <= 50 * 1024 * 1024,
           "Choose a readable " + field + " clip up to 50 MiB.");
    const auto bytes = file.readAll();
    ensure(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() == digest.toLatin1(),
           "The prepared " + field + " changed. Prepare it again before sending.");
    return bytes;
}
Object brokerBody(const Job& job, const QList<QByteArray>& refs) {
    const auto& q = job.request;
    const auto& r = route(q.route);
    Object input{{"prompt", q.prompt}};
    if (r.task == Task::Motion) {
        input["duration"] = q.seconds;
        input["resolution"] = "720p";
        if (r.id != "higgs.animate")
            input["aspect_ratio"] = q.effectiveAspectRatio();
        if (r.id == "higgs.pix" || r.id == "higgs.animate")
            input["generate_audio"] = q.nativeAudio;
        else
            input["prompt_extend"] = false;
        input["seed"] = q.seed;
    }
    QJsonArray images;
    for (const auto& bytes : refs)
        images.append(QString::fromLatin1(bytes.toBase64()));
    return {{"endpoint", r.endpoint}, {"operation", job.id}, {"input", input}, {"images", images}};
}
QString failure(const Reply& reply) {
    const int status = reply.status;
    if (!status)
        return "No response. Check your network connection and the provider’s status.";
    const QString prefix = QString("HTTP %1 · ").arg(status);
    if (status == 401 || status == 403)
        return prefix +
               "Access denied. Test the saved key in Connections and confirm access to this model.";
    if (status == 404 || status == 410)
        return prefix + "Model or result unavailable. Check the account and request ID in provider "
                        "history. Saved results can expire.";
    if (status == 429)
        return prefix + "Provider rate limit reached. Wait before checking again.";
    if (status == 402)
        return prefix + "Insufficient provider credit. Check billing for the selected account.";
    if (status == 400 || status == 422) {
        // Report known input names only. Validation bodies can echo prompts, signed URLs or credentials.
        static const QStringList allowed{
            "prompt",         "duration",        "aspect_ratio", "resolution",
            "image_url",      "start_image_url", "image_urls",   "reference_image_urls",
            "video_url",      "audio_url",       "num_images",   "seed",
            "generate_audio", "image_size",      "model",        "output_format",
            "text",           "voice"};
        QStringList fields;
        for (const QJsonValue detail : data(reply)["detail"].toArray())
            for (const QJsonValue part : detail["loc"].toArray())
                if (allowed.contains(part.toString()) && !fields.contains(part.toString()))
                    fields << part.toString();
        if (!fields.isEmpty())
            return prefix + "Invalid input. Check " + fields.join(", ") +
                   " against the selected model’s requirements.";
        return prefix + "Input rejected. Check the prompt, length, image count and model settings.";
    }
    if (status >= 500)
        return prefix + "Provider unavailable. Check its status and retry the saved receipt later.";
    return prefix + "The service could not complete this request. Check the provider dashboard.";
}
Update retry(const Reply& reply) {
    return {Event::Retry,
            {},
            {},
            reply.status == 202 ? QString() : failure(reply),
            qMax(2, reply.retryAfter)};
}
Update output(const Job& j, const Reply& response) {
    if (response.status == 0 || response.status >= 500 || response.status == 429 ||
        response.status == 202)
        return retry(response);
    if (!success(response.status))
        return {Event::Paused, {}, {}, failure(response)};
    const auto service = route(j.request.route).service;
    auto object = payload(service, response);
    QString file;
    switch (route(j.request.route).task) {
    case Task::Motion:
        file = videoLocation(service, object);
        break;
    case Task::Image:
        file = object["images"].toArray().at(0).toObject()["url"].toString();
        break;
    case Task::Sound:
    case Task::Voice:
    case Task::Score:
        file = object["audio"].toObject()["url"].toString();
        break;
    case Task::Text:
        break;
    }
    if (const auto* live = liveFalRoute(j.request.route); live && file.isEmpty()) {
        const QString key = live->task == Task::Image ? "image" : "video";
        const auto single = object[key];
        const auto first = object[key + "s"].toArray().at(0);
        file = single.toString(single.toObject()["url"].toString());
        if (file.isEmpty())
            file = first.toString(first.toObject()["url"].toString());
        if (file.isEmpty())
            file = object[key + "_url"].toString();
    }
    const QUrl url(file, QUrl::StrictMode);
    if (!trustedFile(url, service))
        return {Event::Paused,
                {},
                {},
                "The provider returned an unsupported download location. Check the provider."};
    return {Event::Complete, {}, url};
}
} // namespace
bool validHost(const QUrl& url) {
    return https(url) && !url.hasQuery() && (url.path().isEmpty() || url.path() == "/");
}
QString Connection::binding() const {
    Object approved{
        {"service", int(service)}, {"name", name}, {"host", host.toString()}, {"identity", identity}};
    return QCryptographicHash::hash(json(approved), QCryptographicHash::Sha256).toHex();
}
Remote::Remote(Connection connection, QByteArray credential, Gate allowed, Wire http)
    : account(std::move(connection)), gate(std::move(allowed)), exchange(std::move(http)) {
    const auto* provider = videoService(account.service);
    ensure(provider && validHost(account.host) &&
               (provider->origin.isEmpty() || account.host == QUrl(provider->origin)),
           "Choose a valid HTTPS broker origin without credentials, path or query.");
    ensure(!credential.isEmpty() && !credential.contains('\r') && !credential.contains('\n'),
           "Set up a connection first.");
    auth = (fal() ? "Key " : "Bearer ") + credential;
}
void Remote::checkAccount(const media::Work& work) const {
    const auto service = account.service;
    const auto info = [&](const QString& path) {
        auto packet = request(path, "GET");
        if (fal())
            packet.url = QUrl("https://api.fal.ai" + path);
        const auto reply = send(packet, work);
        ensure(success(reply.status), failure(reply));
        return payload(service, reply);
    };
    bool accepted = false;
    switch (service) {
    case Service::Fal:
        accepted = !info("/v1/models/pricing?endpoint_id=" + route("fal.kling").endpoint)["prices"]
                        .toArray()
                        .isEmpty();
        break;
    case Service::Runway:
        accepted = info("/v1/organization")["creditBalance"].isDouble();
        break;
    case Service::Replicate:
        accepted = !info("/v1/account")["username"].toString().isEmpty();
        break;
    case Service::Luma:
        accepted = info("/dream-machine/v1/credits")["credit_balance"].isDouble();
        break;
    case Service::Grok: {
        auto status = info("/v1/api-key");
        accepted = status["api_key_blocked"] == false && !status["team_blocked"].toBool() &&
                   !status["api_key_disabled"].toBool();
        break;
    }
    case Service::WaveSpeed:
        accepted = info("/api/v3/balance")["balance"].isDouble();
        break;
    default:
        throw std::invalid_argument("Ask your broker administrator to check this token.");
    }
    ensure(accepted, "Could not confirm access. Check the key and permissions on the provider’s site.");
}
void Remote::verify(const Job& j) const {
    ensure(gate && gate->load(), "You are offline. Enable connections first.");
    ensure(account.service == route(j.request.route).service && account.name == j.request.account &&
               account.binding() == j.request.binding,
           "The connection changed. Reconnect the approved account.");
    ensure(!QUuid(j.id).isNull() && j.seal == digest(j.request), "Request no longer matches approval.");
    auto issue = explain(j.request);
    ensure(issue.isEmpty(), issue);
}
Packet Remote::request(const QString& path, QByteArray method, const Object& object) const {
    Packet packet{account.host.resolved(QUrl(path)), method, auth,
                  object.isEmpty() ? QByteArray() : json(object)};
    if (account.service == Service::Runway)
        packet.runwayVersion = "2024-11-06";
    return packet;
}
Reply Remote::send(const Packet& packet, const media::Work& work) const {
    work.check();
    ensure(gate->load(), "You are offline.");
    return exchange(packet, work);
}
QString Remote::path(const Job& job) const {
    ensure(receipt(job.remote), "Missing provider receipt.");
    switch (account.service) {
    case Service::Fal:
        return "/" + route(job.request.route).endpoint.section('/', 0, 1) + "/requests/" + job.remote;
    case Service::Higgsfield:
        return "/v1/requests/" + job.remote;
    case Service::Runway:
        return "/v1/tasks/" + job.remote;
    case Service::Replicate:
        return "/v1/predictions/" + job.remote;
    case Service::Luma:
        return "/dream-machine/v1/generations/" + job.remote;
    case Service::Grok:
        return "/v1/videos/" + job.remote;
    case Service::WaveSpeed:
        return "/api/v3/predictions/" + job.remote + "/result";
    default:
        throw std::invalid_argument("No saved receipt for this service.");
    }
}
QString Remote::upload(const QByteArray& bytes, const media::Work& work) const {
    return upload(bytes, "image/png", "reference.png", work);
}
QString Remote::upload(const QByteArray& bytes, const QByteArray& contentType,
                       const QString& fileName, const media::Work& work) const {
    Packet prepare{QUrl("https://rest.fal.ai/storage/upload/initiate?storage_type=fal-cdn-v3"), "POST",
                   auth,
                   json({{"content_type", QString::fromLatin1(contentType)}, {"file_name", fileName}})};
    auto reply = send(prepare, work);
    ensure(success(reply.status), "The media upload could not begin. No generation was submitted.");
    const auto info = data(reply);
    QUrl signedUrl(info["upload_url"].toString(), QUrl::StrictMode);
    QUrl publicUrl(info["file_url"].toString(), QUrl::StrictMode);
    ensure(trustedFile(signedUrl, account.service) && trustedFile(publicUrl, account.service),
           "Unexpected upload destination. Nothing was sent there.");
    reply = send({signedUrl, "PUT", {}, bytes, contentType}, work);
    ensure(success(reply.status), "Reference upload failed. No generation was submitted.");
    return publicUrl.toString(QUrl::FullyEncoded);
}
Update Remote::submit(const Workload& input, const media::Work& work) const {
    const auto& j = input.job;
    if (input.maySubmit && !input.maySubmit->load())
        return {Event::Cancelled};
    verify(j);
    ensure(j.phase == Phase::Submitting && j.remote.isEmpty() && !j.cancel,
           "This operation is already submitted or inactive.");
    const auto& r = route(j.request.route);
    Packet packet;
    if (fal() && (r.referenceMode == ReferenceMode::VideoContinue ||
                  r.referenceMode == ReferenceMode::VideoEdit)) {
        const auto video = upload(staged(input, "video", ".mp4"), "video/mp4", "clip.mp4", work);
        packet = request("/" + r.endpoint, "POST", footageBody(j.request, video));
        packet.falRetention = true;
    } else {
        const auto images = inputs(input, work);
        if (fal()) {
            QStringList urls;
            for (const auto& bytes : images)
                urls << upload(bytes, work);
            if (r.id == "fal.narrator")
                urls << upload(staged(input, "voice", ".wav"), "audio/wav", "voice.wav", work);
            packet = request("/" + r.endpoint, "POST", falBody(j.request, urls));
            packet.falRetention = true;
        } else if (account.service == Service::Higgsfield)
            packet = request("/v1/submit", "POST", brokerBody(j, images));
        else
            packet = request("/" + r.endpoint, "POST", videoBody(j.request, images));
    }
    if (input.maySubmit && !input.maySubmit->exchange(false))
        return {Event::Cancelled};
    // Only the generation POST can leave a billable job without a receipt. All local
    // validation, key retrieval and reference preparation have finished by this point.
    try {
        const auto reply = send(packet, work);
        const auto id = payload(account.service, reply)[receiptField(account.service)].toString();
        if (success(reply.status) && receipt(id))
            return {Event::Queued, id};
        if (reply.status >= 400 && reply.status < 500 && reply.status != 408 && reply.status != 409)
            return {Event::Failed, {}, {}, failure(reply)};
    } catch (const std::exception&) {
        return {Event::Uncertain};
    }
    return {Event::Uncertain};
}
Update Remote::inspect(const Workload& input, const media::Work& work) const {
    const auto& job = input.job;
    verify(job);
    const auto service = account.service;
    const auto suffix = fal() || service == Service::Higgsfield ? "/status" : "";
    auto response = send(request(path(job) + suffix, "GET"), work);
    if (response.status == 0 || response.status == 429 || response.status >= 500)
        return retry(response);
    if (!success(response.status))
        return {Event::Paused, {}, {}, failure(response)};
    const auto obj = payload(service, response);
    const auto id = receiptField(service);
    if (obj.contains(id) && obj[id].toString() != job.remote)
        return {Event::Paused, {}, {}, "Provider receipt mismatch."};
    const auto status = obj[service == Service::Luma ? "state" : "status"].toString().toLower();
    if (status == "canceled" || status == "cancelled")
        return {Event::Cancelled};
    if (status == "nsfw" ||
        (service == Service::Grok && obj["video"].toObject()["respect_moderation"] == false))
        return {Event::Failed,
                {},
                {},
                "The provider’s content filter declined this request. Review the prompt and reference "
                "images."};
    if (status == "expired" || status == "deleted")
        return {Event::Failed,
                {},
                {},
                "The provider no longer has this result. Check its history for a saved copy before "
                "ordering again."};
    if (status == "timeout" || status == "aborted")
        return {Event::Failed,
                {},
                {},
                "The provider stopped processing this job. Check the receipt and charges before trying "
                "again."};
    if (status == "failed" || !obj["error"].toString().isEmpty())
        return {Event::Failed,
                {},
                {},
                "Generation failed at the provider. Check this receipt in provider history for details "
                "before retrying."};
    if (status == "in_queue" || status == "queued" || status == "starting" || status == "pending" ||
        status == "throttled" || status == "created")
        return {Event::Queued};
    if (status == "in_progress" || status == "running" || status == "processing" || status == "dreaming")
        return {Event::Running};
    const auto completed = service == Service::Grok                                      ? "done"
                           : service == Service::Runway || service == Service::Replicate ? "succeeded"
                                                                                         : "completed";
    if (status != completed)
        return {
            Event::Paused, {}, {}, "The provider returned an unfamiliar status. Check its dashboard."};
    if (fal())
        response = send(request(path(job), "GET"), work);
    return output(job, response);
}
Update Remote::cancel(const Workload& input, const media::Work& work) const {
    verify(input.job);
    ensure(videoService(account.service)->canCancel,
           "This provider does not support cancellation here.");
    auto result = send(request(path(input.job) + "/cancel", fal() ? "PUT" : "POST"), work);
    if (account.service == Service::Replicate) {
        const auto obj = data(result);
        if (success(result.status) && obj["id"] == input.job.remote && obj["status"] == "canceled")
            return {Event::Cancelled};
        return {Event::Running};
    }
    if ((fal() && result.status == 200 && data(result)["status"] == "OK") ||
        (!fal() && result.status == 202))
        return {Event::Cancelled};
    return {Event::Running,
            {},
            {},
            "Cancellation is not confirmed. The provider may still complete and charge for this job."};
}
Result Remote::download(const Workload& input, const QUrl& url, const media::Engine& engine,
                        const media::Work& work) const {
    verify(input.job);
    ensure(trustedFile(url, account.service) && input.job.phase == Phase::Downloading &&
               receipt(input.job.remote),
           "Unapproved download. Check the provider.");
    const auto kind = route(input.job.request.route).task;
    const int cap = (kind == Task::Motion ? 512 : kind == Task::Image ? 40 : 90) * 1024 * 1024;
    auto reply = send({url, "GET", {}, {}, {}, cap}, work);
    ensure(reply.status == 200, failure(reply));
    ensure(!reply.body.isEmpty() && reply.body.size() <= cap,
           "Download incomplete or too large. Resume to refresh the result.");
    QTemporaryDir temporary;
    ensure(temporary.isValid(), "Cannot stage provider media.");
    const auto name = kind == Task::Image    ? "image.png"
                      : kind == Task::Motion ? "movie.mp4"
                      : url.path().endsWith(".wav", Qt::CaseInsensitive) ? "sound.wav"
                                                                         : "sound.mp3";
    QFile file(temporary.filePath(name));
    ensure(file.open(QIODevice::WriteOnly) && file.write(reply.body) == reply.body.size() &&
               file.flush(),
           "Not enough disk space for this download.");
    file.close();
    work.check();
    return creative::acceptOutput(input, engine, file.fileName(), work);
}
} // namespace aureon::providers

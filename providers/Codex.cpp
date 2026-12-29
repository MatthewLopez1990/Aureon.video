#include "ClientProcess.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace aureon::providers::client {
namespace {
using Object = QJsonObject;
using media::ensure;
constexpr auto retry =
    "Codex couldn’t finish. Check the plan and update or reconnect Codex in Connections.";
class Server {
  public:
    explicit Server(Process& process, bool image) : cli(process) {
        QStringList args{"app-server",
                         "--listen",
                         "stdio://",
                         "-c",
                         "model_provider=\"openai\"",
                         "-c",
                         "cli_auth_credentials_store=\"keyring\"",
                         "-c",
                         "forced_login_method=\"chatgpt\"",
                         "-c",
                         "web_search=\"disabled\"",
                         "-c",
                         "history.persistence=\"none\""};
        for (const auto& feature : {"apps", "plugins", "hooks", "shell_tool", "unified_exec",
                                    "multi_agent", "memories", "computer_use"})
            args << "--disable" << feature;
        args << (image ? "--enable" : "--disable") << "image_generation";
        cli.start(args);
        call("initialize", {{"clientInfo", Object{{"name", "aureon_video"},
                                                  {"title", "Aureon.video"},
                                                  {"version", QCoreApplication::applicationVersion()}}},
                            {"capabilities", Object{}}});
        send({{"method", "initialized"}, {"params", Object{}}});
    }
    Object call(const QString& method, const Object& params = {}, bool optional = false) {
        const auto id = ++serial;
        send({{"method", method}, {"id", id}, {"params", params}});
        for (;;) {
            const auto reply = receive();
            if (reply["id"].toInt() == id) {
                if (optional && reply["error"].toObject()["code"] == -32601)
                    return {};
                ensure(reply["result"].isObject(), retry);
                return reply["result"].toObject();
            }
            if (reply["method"] == "account/login/completed" || reply["method"] == "item/completed" ||
                reply["method"] == "turn/completed") {
                ensure(buffer.size() < 32, retry);
                buffer.append(reply);
            }
        }
    }
    Object next() { return buffer.empty() ? receive() : buffer.takeFirst(); }

  private:
    void send(const Object& obj) { cli.send(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n'); }
    Object receive() {
        auto msg = QJsonDocument::fromJson(cli.line()).object();
        ensure(!msg.isEmpty(), retry);
        // No tool approvals, external credentials, or server-initiated requests.
        ensure(!msg.contains("method") || !msg.contains("id"),
               "Codex requested an extra action. Nothing was approved.");
        return msg;
    }
    Process& cli;
    int serial = 0;
    QList<Object> buffer;
};
void login(Server& server, const std::function<bool(const QUrl&)>& browse) {
    auto started = server.call("account/login/start", {{"type", "chatgpt"}});
    const auto loginId = started["loginId"].toString();
    QUrl url(started["authUrl"].toString(), QUrl::StrictMode);
    const QStringList trusted{"auth.openai.com", "chatgpt.com", "auth.chatgpt.com"};
    ensure(!loginId.isEmpty() && url.isValid() && url.scheme() == "https" && url.userInfo().isEmpty() &&
               url.port(443) == 443 && trusted.contains(url.host()) && browse && browse(url),
           "Couldn’t open the ChatGPT sign-in page. Update Codex and try again.");
    for (;;) {
        const auto message = server.next();
        const auto params = message["params"].toObject();
        if (message["method"] == "account/login/completed" && params["loginId"] == loginId) {
            ensure(params["success"] == true, "ChatGPT sign-in wasn’t completed. Try connecting again.");
            return;
        }
    }
}
QByteArray imageBytes(const Object& item, const Process& cli) {
    ensure(item["status"] == "completed" && !item["failure"].isObject(),
           "Codex couldn’t finish this image. Check the account’s image limits.");
    const auto encoded = item["result"].toString().toLatin1();
    if (!encoded.isEmpty())
        return QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    const QFileInfo saved(item["savedPath"].toString());
    const auto path = saved.canonicalFilePath();
    const auto generated = [&](const QString& base) {
        const auto root = QDir(base).canonicalPath();
        return !root.isEmpty() && path.startsWith(root + "/generated_images/");
    };
    ensure((generated(cli.profile) || generated(cli.directory())) && saved.isFile() &&
               !saved.isSymLink() && saved.size() <= 40 * 1024 * 1024,
           "No usable image came back from Codex. Try creating it in ChatGPT and importing the file.");
    QFile file(path);
    ensure(file.open(QIODevice::ReadOnly), "Could not read the image returned by Codex.");
    return file.read(40 * 1024 * 1024 + 1);
}
QByteArray receiveTurn(Server& server, const QString& thread, const QString& turn, bool image,
                       const Process& cli) {
    QByteArray output;
    for (;;) {
        const auto message = server.next();
        const auto params = message["params"].toObject();
        if (params["threadId"] != thread)
            continue;
        if (message["method"] == "turn/completed") {
            const auto summary = params["turn"].toObject();
            if (summary["id"] != turn)
                continue;
            ensure(summary["status"] == "completed", retry);
            ensure(!output.isEmpty() && output.size() <= (image ? 40 * 1024 * 1024 : 128 * 1024),
                   image ? "Codex didn’t return a usable image. Use ChatGPT and import the saved file."
                         : retry);
            return output;
        }
        if (message["method"] != "item/completed" || params["turnId"] != turn)
            continue;
        const auto item = params["item"].toObject();
        if (image && item["type"] == "imageGeneration") {
            ensure(output.isEmpty(), "Codex returned more than one image. Review them in ChatGPT.");
            output = imageBytes(item, cli);
        }
        if (!image && item["type"] == "agentMessage" &&
            (!item["phase"].isString() || item["phase"] == "final_answer"))
            output = item["text"].toString().toUtf8();
    }
}
Object text(const QString& words) {
    return {{"type", "text"}, {"text", words}, {"text_elements", QJsonArray{}}};
}
QString attach(const Process& cli, const QString& name, const QByteArray& bytes) {
    QFile file(cli.directory() + "/" + name);
    ensure(file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes) == bytes.size() &&
               file.flush(),
           "Couldn’t prepare the footage for Codex.");
    return file.fileName();
}
bool canHear(Server& server, const QString& model) {
    for (const auto& value : server.call("model/list", {}, true)["data"].toArray()) {
        const auto entry = value.toObject();
        if (entry["model"] == model)
            return entry["inputModalities"].toArray().contains("audio");
    }
    return false;
}
void show(QJsonArray& inputs, const QList<Exhibit>& exhibits, bool hears, const Process& cli) {
    qsizetype size = 0;
    for (const auto& e : exhibits)
        size += e.image.size() + e.wav.size() + e.label.size();
    ensure(exhibits.size() <= 128 && size <= 160 * 1024 * 1024,
           "This is too much footage to watch at once. Edit a shorter part.");
    int number = 0;
    for (const auto& e : exhibits) {
        ++number;
        inputs.append(text(e.label));
        if (!e.image.isEmpty())
            inputs.append(Object{{"type", "localImage"},
                                 {"path", attach(cli,
                                                 QString("shot-%1.%2").arg(number).arg(
                                                     e.image.startsWith("\xff\xd8") ? "jpg" : "png"),
                                                 e.image)},
                                 {"detail", "high"}});
        if (hears && !e.wav.isEmpty())
            inputs.append(Object{{"type", "localAudio"},
                                 {"path", attach(cli, QString("shot-%1.wav").arg(number), e.wav)}});
    }
}
QByteArray turn(Server& server, const SdkRequest& request, const Process& cli, bool hears) {
    const auto opened = server.call("thread/start", {{"cwd", cli.directory()},
                                                     {"ephemeral", true},
                                                     {"modelProvider", "openai"},
                                                     {"sandbox", "read-only"},
                                                     {"approvalPolicy", "never"},
                                                     {"baseInstructions", request.instruction}});
    const auto thread = opened["thread"].toObject()["id"].toString();
    ensure(!thread.isEmpty() && opened["modelProvider"] == "openai",
           "Couldn’t confirm the ChatGPT provider. Reconnect Codex.");
    Object params{
        {"threadId", thread},
        {"approvalPolicy", "never"},
        {"sandboxPolicy", Object{{"type", "readOnly"}, {"networkAccess", false}}},
        {"input", QJsonArray{text(request.material)}}};
    if (!request.model.isEmpty())
        params["model"] = request.model;
    const bool image = request.action == SdkAction::Image;
    if (!image)
        params["outputSchema"] = request.schema;
    if (request.highEffort || !request.effort.isEmpty())
        params["effort"] = request.effort.isEmpty() ? QString("high") : request.effort;
    auto images = request.extraSheets;
    if (!request.referencePng.isEmpty())
        images.prepend(request.referencePng);
    ensure(images.size() <= 12, "Too many edit sheets for this request.");
    auto inputs = params["input"].toArray();
    for (int i = 0; i < images.size(); ++i)
        inputs.append(Object{{"type", "localImage"},
                             {"path", attach(cli, QString("frame-%1.png").arg(i + 1), images[i])}});
    show(inputs, request.exhibits, hears, cli);
    params["input"] = inputs;
    const auto id = server.call("turn/start", params)["turn"].toObject()["id"].toString();
    ensure(!id.isEmpty(), retry);
    return receiveTurn(server, thread, id, image, cli);
}
} // namespace
SdkReply chatgpt(Process& cli, const SdkRequest& request,
                 const std::function<bool(const QUrl&)>& browse) {
    Server server(cli, request.action == SdkAction::Image || request.action == SdkAction::Connect);
    if (request.action == SdkAction::SignOut) {
        server.call("account/logout");
        return {};
    }
    const auto read = [&] { return server.call("account/read", {{"refreshToken", false}}); };
    auto state = read();
    if (request.action == SdkAction::Connect && state["account"].isNull()) {
        login(server, browse);
        state = read();
    }
    const auto account = state["account"].toObject();
    ensure(account["type"] == "chatgpt",
           "Sign in with your ChatGPT subscription in Connections. API billing is separate.");
    auto reply = identify(request, state["userId"].toString(account["email"].toString()),
                          account["workspaceName"].toString(), account["planType"].toString());
    if (request.action != SdkAction::Write)
        reply.images =
            server.call("modelProvider/capabilities/read", {}, true)["imageGeneration"] == true;
    if (request.action == SdkAction::Connect)
        return reply;
    ensure(request.action != SdkAction::Image || reply.images,
           "Codex does not offer image generation here. Open ChatGPT and import the saved image.");
    const bool sounds = std::ranges::any_of(request.exhibits, [](const Exhibit& e) { return !e.wav.isEmpty(); });
    reply.heard = sounds && canHear(server, request.model);
    reply.output = turn(server, request, cli, reply.heard);
    return reply;
}
} // namespace aureon::providers::client

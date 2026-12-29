#include "ClientProcess.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace aureon::providers {
using media::ensure;
namespace {
QStringList searchPaths() {
    QStringList paths;
#ifdef Q_OS_MACOS
    paths << "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin"
          << "/Applications/Codex.app/Contents/Resources"
          << QDir::homePath() + "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin"
          << "/opt/homebrew/bin" << "/usr/local/bin";
#endif
    paths << QDir::homePath() + "/.local/bin" << QDir::homePath() + "/.npm-global/bin";
    for (const auto& path :
         qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts))
        if (QDir::isAbsolutePath(path) && QDir(path) != QDir::current())
            paths << path;
    paths.removeDuplicates();
    return paths;
}
QProcessEnvironment environment(const QString& name, const QString& profile) {
    QProcessEnvironment env;
    // In particular, never inherit API keys, custom gateways or SDK bearer tokens.
    for (const auto& key : {"HOME", "USER", "LOGNAME", "LANG", "LC_ALL", "TMPDIR", "TMP", "TEMP",
                            "SYSTEMROOT", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "DISPLAY",
                            "XDG_RUNTIME_DIR", "DBUS_SESSION_BUS_ADDRESS", "WAYLAND_DISPLAY"})
        if (qEnvironmentVariableIsSet(key))
            env.insert(key, qEnvironmentVariable(key));
    env.insert("PATH", searchPaths().join(QDir::listSeparator()));
    env.insert(name, profile);
    return env;
}
} // namespace
namespace client {
Process::Process(const QString& executable, const QString& folder, const Gate& gate,
                 const media::Work& task, int seconds)
    : profile(folder), program(executable), patience(seconds), online(gate), work(task) {
    ensure(!program.isEmpty() && QFileInfo(program).isAbsolute() && QFileInfo(program).isExecutable(),
           "Install or update the official client, then try connecting again.");
    ensure(scratch.isValid() && QDir().mkpath(profile) && !QFileInfo(profile).isSymLink(),
           "Could not open the sign-in folder for this device.");
    process.setWorkingDirectory(scratch.path());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setProcessEnvironment(environment(
        QFileInfo(profile).fileName() == "chatgpt" ? "CODEX_HOME" : "CLAUDE_CONFIG_DIR", profile));
    elapsed.start();
}
Process::~Process() {
    if (process.state() == QProcess::NotRunning)
        return;
    process.closeWriteChannel();
    if (!process.waitForFinished(200)) {
        process.terminate();
        if (!process.waitForFinished(800)) {
            process.kill();
            process.waitForFinished(1000);
        }
    }
}
void Process::check() const {
    work.check();
    ensure(online && online->load(), "Aureon is offline. Allow connections first.");
    ensure(elapsed.elapsed() < patience * 1000LL, "The provider took too long. Check the account before retrying.");
}
void Process::start(const QStringList& args) {
    check();
    process.start(program, args);
    ensure(process.waitForStarted(5000),
           "Could not start the provider’s client. Check its installation.");
}
void Process::send(const QByteArray& bytes) {
    check();
    ensure(process.write(bytes) == bytes.size(), "Could not pass the request to the provider’s client.");
}
QByteArray Process::line() {
    for (;;) {
        check();
        ensure(process.bytesAvailable() <= 60 * 1024 * 1024, "The image response was too large.");
        if (process.canReadLine())
            return process.readLine();
        ensure(process.state() != QProcess::NotRunning,
               "Codex closed early. Update ChatGPT or Codex and reconnect in Connections.");
        process.waitForReadyRead(80);
    }
}
QByteArray Process::finish(const QStringList& args, const QByteArray& input, bool status) {
    start(args);
    if (!input.isEmpty())
        send(input);
    process.closeWriteChannel();
    while (process.state() != QProcess::NotRunning) {
        process.waitForFinished(80);
        check();
        ensure(process.bytesAvailable() < 2 * 1024 * 1024, "The writing response was too large.");
    }
    const auto output = process.readAllStandardOutput();
    ensure(process.exitStatus() == QProcess::NormalExit &&
               (process.exitCode() == 0 || (status && !output.isEmpty())),
           "Claude Code couldn’t finish. Update Claude Code, check your sign-in and plan limits, then "
           "try again.");
    return output;
}
SdkReply identify(const SdkRequest& request, const QString& id, const QString& workspace,
                  const QString& plan) {
    ensure(!id.isEmpty(), "This client couldn’t identify your subscription. Sign in again.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(request.service.toUtf8());
    hash.addData("|");
    hash.addData(id.toUtf8());
    hash.addData("|");
    hash.addData(workspace.toUtf8());
    const QString binding = QString::fromLatin1(hash.result().toHex());
    ensure(request.action == SdkAction::Connect || request.binding == binding,
           "The signed-in account changed. Reconnect and review the request again.");
    const QString name = request.service == "chatgpt" ? "ChatGPT" : "Claude";
    static const QRegularExpression shortName("\\A[A-Za-z0-9_ -]{1,30}\\z");
    if (!shortName.match(plan).hasMatch())
        return {binding, name};
    auto title = plan;
    title[0] = title.front().toUpper();
    return {binding, name + " · " + title};
}
SdkReply claude(Process& cli, const SdkRequest& request) {
    ensure(request.action != SdkAction::Image, "Choose an image provider in Assets.");
    const QStringList auth{"--safe-mode", "auth"};
    if (request.action == SdkAction::SignOut) {
        cli.finish(auth + QStringList{"logout"});
        return {};
    }
    const auto status = [&] {
        const auto result = cli.finish(auth + QStringList{"status", "--json"}, {}, true);
        auto account = QJsonDocument::fromJson(result).object();
        ensure(account["loggedIn"].isBool(), "Update Claude Code to check the signed-in account.");
        return account;
    };
    auto account = status();
    if (request.action == SdkAction::Connect && account["loggedIn"] == false) {
        cli.finish(auth + QStringList{"login", "--claudeai"});
        account = status();
    }
    ensure(account["loggedIn"] == true && account["authMethod"] == "claude.ai" &&
               account["apiProvider"] == "firstParty",
           "Sign in with a Claude subscription through Claude Code. API keys are separate.");
    auto reply = identify(request, account["email"].toString(), account["orgId"].toString(),
                          account["subscriptionType"].toString());
    if (request.action == SdkAction::Connect)
        return reply;
    const QStringList flags{
        "--safe-mode",
        "--restricted",
        "-p",
        "--tools",
        "",
        "--strict-mcp-config",
        "--disable-slash-commands",
        "--no-session-persistence",
        "--permission-mode",
        "dontAsk",
        "--output-format",
        "json",
        "--json-schema",
        QString::fromUtf8(QJsonDocument(request.schema).toJson(QJsonDocument::Compact)),
        "--system-prompt",
        request.instruction};
    QString material = request.material;
    for (const auto& e : request.exhibits)
        material += "\n\n" + e.label;
    const auto result = QJsonDocument::fromJson(cli.finish(flags, material.toUtf8())).object();
    ensure(result["type"] == "result" && result["is_error"] == false &&
               result["structured_output"].isObject(),
           "Claude couldn’t finish this suggestion. Check the plan and try a shorter passage.");
    reply.output = QJsonDocument(result["structured_output"].toObject()).toJson(QJsonDocument::Compact);
    return reply;
}
} // namespace client
SdkClients SdkClients::installed() {
    auto paths = searchPaths();
    return {QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/SignIns",
            QStandardPaths::findExecutable("codex", paths),
            QStandardPaths::findExecutable("claude", paths),
            [](const QUrl& url) { return QDesktopServices::openUrl(url); }};
}
SdkReply SdkClients::run(const SdkRequest& request, const Gate& gate, const media::Work& work) const {
    work.check();
    ensure(gate && gate->load(), "Aureon is offline. Allow connections first.");
    const bool chat = request.service == "chatgpt";
    ensure(chat || request.service == "claude", "Choose a supported subscription.");
    if (request.action == SdkAction::Write || request.action == SdkAction::Image) {
        ensure(!request.material.trimmed().isEmpty() && request.material.size() <= 7500 &&
                   !request.instruction.isEmpty() &&
                   (request.action == SdkAction::Image || !request.schema.isEmpty()),
               "Review a passage of up to 7,500 characters first.");
    }
    ensure(chat || std::ranges::all_of(request.exhibits, [](const Exhibit& e) { return e.image.isEmpty() && e.wav.isEmpty(); }),
           "Connect ChatGPT to have your footage watched.");
    // Watching and hearing a whole film takes several minutes.
    client::Process process(chat ? codex : claude, QDir(root).filePath(request.service), gate, work,
                            request.exhibits.isEmpty() ? 300 : 1200);
    return chat ? client::chatgpt(process, request, browse) : client::claude(process, request);
}
} // namespace aureon::providers

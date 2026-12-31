#include "Checks.hpp"
#include "providers/Subscriptions.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <thread>

using namespace aureon;
using namespace aureon::providers;
using Object = QJsonObject;
namespace {
void send(const Object& object) {
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    std::cout << bytes.constData() << std::endl;
}
QByteArray contents(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
QString mode(const QString& home) { return QString::fromUtf8(contents(home + "/mode")); }
void remember(const QString& path, const QByteArray& text) {
    QFile file(path);
    check(file.open(QIODevice::WriteOnly) && file.write(text) == text.size(), "Fixture record");
}
Object cinematicPlan(const QString& scene) {
    return {{"beats", QJsonArray{Object{{"scene", scene},
                                        {"sky", "#042045"},
                                        {"accent", "#77bbff"},
                                        {"headline", "Evening snow"},
                                        {"detail", ""},
                                        {"weight", 2},
                                        {"energy", 100},
                                        {"layout", "left"},
                                        {"picture", 0},
                                        {"join", "cut"},
                                        {"curve", "smooth"}}}}};
}
int claude(const QStringList& args) {
    const auto home = qEnvironmentVariable("CLAUDE_CONFIG_DIR");
    const auto state = mode(home);
    check(!home.isEmpty() && args.contains("--safe-mode"), "Isolated Claude profile");
    if (args.contains("login")) {
        check(args.contains("--claudeai"), "Use Claude plan login");
        remember(home + "/mode", "ready");
    } else if (args.contains("logout")) {
        remember(home + "/mode", "out");
    } else if (args.contains("status")) {
        send({{"loggedIn", state != "out"},
              {"authMethod", state == "key" ? "api_key" : "claude.ai"},
              {"apiProvider", "firstParty"},
              {"email", "person@example.org"},
              {"subscriptionType", "pro"}});
        return state == "out";
    } else {
        check(args.contains("-p") && args.contains("--strict-mcp-config") &&
                  args.contains("--no-session-persistence") && args.contains("--json-schema") &&
                  args.contains("--tools") && args.value(args.indexOf("--tools") + 1).isEmpty(),
              "Restricted Claude request");
        QTextStream input(stdin);
        const auto material = input.readAll();
        check(material.contains("Evening snow"), "Claude receives material on stdin");
        if (material.contains("with exhibits"))
            check(material.contains("Earlier notes"), "Longer notes follow the request");
        const bool motion = args.value(args.indexOf("--json-schema") + 1).contains("\"beats\"");
        if (motion)
            check(material.contains("orbit") && !material.contains("/Users/"),
                  "Reviewed plan passed to Claude");
        send({{"type", "result"},
              {"is_error", state == "failed"},
              {"structured_output",
               motion ? cinematicPlan("aurora") : Object{{"text", "Snow falls at dusk."}}}});
    }
    return 0;
}
// Two shots of the evening, the second one first, with their sounds overlapping.
Object eveningCut(bool review) {
    const auto cut = [](int clip, double in, double out, const char* join, const char* title) {
        return Object{{"clip", clip}, {"in", in}, {"out", out}, {"join", join}, {"joinSeconds", .5}, {"sound", "bed"},
                      {"lead", .5}, {"tail", 1}, {"slip", false}, {"level", 0}, {"hush", QJsonArray{}}, {"keep", QJsonArray{}},
                      {"title", title}, {"logo", false}, {"why", "The light comes first."}};
    };
    Object plan{{"fadeUp", .5}, {"fadeDown", 1}, {"echoes", QJsonArray{}},
                {"cuts", QJsonArray{cut(2, 2.5, review ? 5 : 6, "cut", "Snow"), cut(1, 0, 3, "dissolve", "")}}};
    const auto log = [](int clip) {
        return Object{{"clip", clip}, {"sees", "Snow at dusk"}, {"hears", "Wind"}, {"speech", QJsonArray{}}, {"music", false},
                      {"look", "snow"}, {"flaws", ""}};
    };
    if (review) {
        plan["verdict"] = "revise";
        plan["notes"] = "The first shot stays too long.";
    } else {
        plan["plan"] = "Open on the light.";
        plan["log"] = QJsonArray{log(1), log(2)};
    }
    return plan;
}
int codex(const QStringList& args) {
    const auto home = qEnvironmentVariable("CODEX_HOME");
    auto state = mode(home);
    check(!home.isEmpty() && args.contains("stdio://") && args.contains("shell_tool") &&
              args.contains("hooks"),
          "Codex profile and tools");
    QTextStream stream(stdin);
    while (!stream.atEnd()) {
        const auto message = QJsonDocument::fromJson(stream.readLine().toUtf8()).object();
        const auto method = message["method"].toString();
        const auto params = message["params"].toObject();
        const auto answer = [&](const Object& result) {
            send({{"id", message["id"]}, {"result", result}});
        };
        if (method == "initialize")
            answer({{"userAgent", "AureonTest"}});
        else if (method == "initialized")
            continue;
        else if (method == "account/read") {
            if (state == "wait") {
                QThread::sleep(10);
                return 0;
            }
            Object account{{"type", state == "key" ? "apiKey" : "chatgpt"},
                           {"planType", "plus"},
                           {"email", state == "other" ? "other@example.org" : "person@example.org"}};
            answer({{"account",
                     state == "out" || state == "unsafe" ? QJsonValue::Null : QJsonValue(account)}});
        } else if (method == "account/login/start") {
            check(params["type"] == "chatgpt", "Managed ChatGPT sign-in");
            answer({{"type", "chatgpt"},
                    {"loginId", "id"},
                    {"authUrl", state == "unsafe" ? "https://auth.openai.com.example.org/login"
                                                  : "https://auth.openai.com/login"}});
            state = "ready";
            send({{"method", "account/login/completed"},
                  {"params", Object{{"loginId", "id"}, {"success", true}}}});
        } else if (method == "account/logout") {
            remember(home + "/mode", "out");
            answer({});
        } else if (method == "model/list") {
            QJsonArray senses{"text", "image"};
            if (state != "deaf")
                senses.append("audio");
            answer({{"data", QJsonArray{Object{{"model", "gpt-6.3-astra"}, {"inputModalities", senses}}}}});
        } else if (method == "modelProvider/capabilities/read") {
            answer({{"imageGeneration", state != "noImages"}});
        } else if (method == "thread/start") {
            check(params["sandbox"] == "read-only" && params["ephemeral"] == true &&
                      params["approvalPolicy"] == "never" && params["modelProvider"] == "openai",
                  "Ephemeral, read-only Codex thread");
            answer({{"thread", Object{{"id", "thread"}}}, {"modelProvider", "openai"}});
        } else if (method == "turn/start") {
            remember(home + "/turn", "started");
            const auto prompt = params["input"].toArray().at(0).toObject()["text"].toString();
            check(prompt.contains("Evening snow"), "Codex receives reviewed text");
            const auto inputs = params["input"].toArray();
            if (prompt.contains("with exhibits")) {
                QStringList kinds;
                for (const auto& value : inputs) {
                    const auto item = value.toObject();
                    kinds << item["type"].toString();
                    if (item.contains("path"))
                        check(QFileInfo(item["path"].toString()).canonicalPath() ==
                                  QDir::current().canonicalPath(),
                              "Exhibits stay in the disposable client directory");
                    if (item["type"] == "localImage")
                        check(item["detail"] == "high", "Frames are looked at closely");
                    if (item["type"] == "localAudio")
                        check(contents(item["path"].toString()) == "wav-data" &&
                                  item["path"].toString().endsWith(".wav"),
                              "A shot's sound arrives unchanged");
                }
                check(kinds.join(' ') == (state == "deaf"
                                              ? "text text localImage text"
                                              : "text text localImage localAudio text localAudio"),
                      "Each shot is named, then shown, then heard");
                check(inputs.at(1).toObject()["text"] == "Shot 1. The field" && params["effort"] == "medium",
                      "A shot's name comes before its frames");
            } else if (prompt.contains("filmmaker's direction")) {
                // An editor watches and hears every shot, then the finished cut. A composer sees the film.
                const auto wanted = params["outputSchema"].toObject()["properties"].toObject();
                QStringList kinds;
                QString told;
                for (const auto& value : inputs) {
                    kinds << value.toObject()["type"].toString().remove("local");
                    told += value.toObject()["text"].toString();
                }
                // A composer takes the time to think a whole piece through.
                check(params["model"] == "gpt-6.3-astra" && params["effort"] == (wanted.contains("sections") ? "high" : "medium") && !told.contains("Golden Hour") &&
                          !told.contains("/Users/") && !told.contains(".mp4"),
                      "Footage is described without file names or places");
                const auto order = kinds.join(' ');
                if (wanted.contains("verdict")) {
                    check(order == "text text Audio text Image", "The second look hears the whole mix and sees every join");
                    remember(home + "/reviewed", "second pass");
                } else if (wanted.contains("cuts"))
                    check(order == "text text Image Audio text Image Audio" && told.contains("Shot 2."),
                          "Every shot is named, seen and heard");
                else if (wanted.contains("sections")) {
                    check(told.contains("Shots, by the second they start") &&
                              order == (told.contains("Your earlier score") ? "text text Audio text Image" : "text text Image"),
                          "A composer sees the film, and hears it when a score is revised");
                    remember(home + "/composed", told.toUtf8());
                }
            } else if (prompt.contains("suspects")) {
                const auto request = QJsonDocument::fromJson(prompt.toUtf8()).object();
                const auto sheet = QImage(inputs.last().toObject()["path"].toString());
                check(params["model"] == "gpt-6.3-astra" && inputs.size() >= 2 && inputs.size() <= 13 &&
                          sheet.width() == 6 * 256 && request["frames"].toInt() > 0 &&
                          !prompt.contains("/Users/"),
                      "Numbered frames of one shot, with what the local check found");
            } else if (prompt.contains("Skier") &&
                       (prompt.contains("profile") || prompt.contains("behind"))) {
                check(inputs.size() == 2, "Supply the first generated identity as one guide frame");
                const auto image = inputs.last().toObject();
                const auto file = image["path"].toString();
                check(image["type"] == "localImage" &&
                          QFileInfo(file).canonicalPath() == QDir::current().canonicalPath() &&
                          !QFileInfo(file).isSymLink() && QImage(file).size() == QSize(24, 24),
                      "Only the bounded PNG in the disposable client directory is sent");
            } else if (prompt.startsWith("Request\n")) {
                check(params["model"] == "gpt-6.3-astra" && inputs.size() == 2 &&
                          QImage(inputs.last().toObject()["path"].toString()).width() == 3 * 384 &&
                          prompt.contains("\n\nClips\n0.0–") && !prompt.contains("/Users/"),
                      "A designer sees frames of the film and what is in it");
            } else if (prompt.contains("attached film frame"))
                check(inputs.size() == 2 &&
                          QImage(inputs.last().toObject()["path"].toString()).size() == QSize(1280, 720),
                      "A thumbnail starts from the chosen film frame");
            else
                check(inputs.size() == 1, "Other tasks cannot inherit images");
            answer({{"turn", Object{{"id", "turn"}}}});
            const auto completed = [&](const Object& item) {
                send({{"method", "item/completed"},
                      {"params", Object{{"threadId", "thread"}, {"turnId", "turn"}, {"item", item}}}});
            };
            if (params["outputSchema"].isObject()) {
                const auto fields = params["outputSchema"].toObject()["properties"].toObject();
                // A designer that first puts its words in the middle and lowers them when it looks again.
                const auto graphic = [](const QString& words, double start, double y, const QString& accent) {
                    return Object{
                        {"name", words}, {"start", start}, {"seconds", 3}, {"palette", QJsonArray{"#101418", "#ffffff", accent}},
                        {"elements", QJsonArray{Object{{"id", "e1"}, {"name", "Words"}, {"shape", "text"}, {"text", words},
                                                       {"x", .5}, {"y", y}, {"w", .8}, {"size", .1}, {"fill", "@2"}}}}};
                };
                const bool onScreen = prompt.contains("The graphic is on screen from");
                const QJsonArray designs =
                    prompt.contains("whole film") ? QJsonArray{graphic("Opening", .5, .5, "#e8b95a"), graphic("The end", 6, .5, "#e8b95a")}
                    : prompt.contains("red")      ? QJsonArray{graphic("Evening Snow", 0, .8, "#ff2030")}
                    : onScreen                    ? QJsonArray{graphic("Evening Snow", 0, .8, "#e8b95a")}
                                                  : QJsonArray{graphic("Evening Snow", 0, .5, "#e8b95a")};
                const QString draft =
                    fields.contains("beats")
                        ? QString::fromUtf8(QJsonDocument(cinematicPlan("orbit")).toJson())
                    : fields.contains("graphics")
                        ? QString::fromUtf8(QJsonDocument(Object{{"graphics", designs},
                                                                 {"note", "Set low, under the pines."}})
                                                .toJson())
                    : fields.contains("method") && prompt.contains("picture")
                        ? R"({"method":"edit","remove":[],"from":10,"to":90,"prompt":"Evening snow falls. Keep everything else the same.","opening":"same","note":"Snow will fall in this part."})"
                    : fields.contains("method") && prompt.contains("again")
                        ? R"({"method":"remake","remove":[],"from":0,"to":0,"prompt":"Evening snow falls as a box glides right in one smooth motion.","opening":"same","note":"The motion slips back and no frames can hide it."})"
                    : fields.contains("method")
                        ? R"({"method":"smooth","remove":[{"first":60,"count":4}],"from":0,"to":0,"prompt":"","opening":"same","note":"The motion goes back at frame 60."})"
                    : fields.contains("cuts") && (prompt.contains("invalid") || (prompt.contains("bad review") && fields.contains("verdict")))
                        ? R"({"verdict":"revise","cuts":[{"clip":42,"in":0,"out":1}],"echoes":[]})"
                    : fields.contains("cuts")
                        ? QString::fromUtf8(QJsonDocument(eveningCut(fields.contains("verdict"))).toJson())
                    : fields.contains("sections") && prompt.contains("no composer")
                        ? R"({"title":"Nothing","sections":[]})"
                    : fields.contains("sections")
                        ? R"({"title":"Dusk","about":"Slow and hopeful.","room":0.5,"players":[{"instrument":"felt","level":1,"pan":0}],"sections":[{"name":"One","start":0,"bars":2,"beats":4,"parts":[{"player":1,"notes":"1:1 D4,A4 4 5; 2:1 F4 4 4"}]}]})"
                    : fields.contains("shots")
                        ? R"({"shots":[{"title":"Sky","action":"Snow above the pines","seconds":5},{"title":"Lane","action":"Footprints in snow","seconds":5},{"title":"Light","action":"Dawn","seconds":5}]})"
                    : fields.contains("references")
                        ? R"({"references":[{"name":"Pine","kind":"Prop","notes":"Evening snow on the branches"}]})"
                        : R"({"text":"Snow falls at dusk."})";
                completed({{"type", "agentMessage"}, {"phase", "final_answer"}, {"text", draft}});
                completed(
                    {{"type", "agentMessage"}, {"phase", "commentary"}, {"text", "not the answer"}});
            } else {
                Object image{{"type", "imageGeneration"}, {"status", "completed"}};
                if (state == "project") {
                    QImage png(24, 24, QImage::Format_RGB32);
                    png.fill(Qt::blue);
                    QBuffer buffer;
                    buffer.open(QIODevice::WriteOnly);
                    check(png.save(&buffer, "PNG"), "Test image");
                    image["result"] = QString::fromLatin1(buffer.data().toBase64());
                } else if (state == "escape")
                    image["savedPath"] = home + "/mode";
                else if (state == "saved" || state == "workspace") {
                    const auto root = state == "saved" ? home + "/generated_images/thread"
                                                       : QDir::currentPath() + "/generated_images";
                    QDir().mkpath(root);
                    auto path = root + "/frame.png";
                    remember(path, "png-data");
                    image["savedPath"] = path;
                } else
                    image["result"] = QString::fromLatin1(QByteArray("png-data").toBase64());
                completed(image);
            }
            send({{"method", "turn/completed"},
                  {"params",
                   Object{{"threadId", "thread"},
                          {"turn", Object{{"id", "turn"},
                                          {"status", state == "failed" ? "failed" : "completed"}}}}}});
        } else
            return 2;
    }
    return 0;
}
void exercise(const QString& service) {
    QTemporaryDir scratch;
    const auto program = QCoreApplication::applicationFilePath();
    int opened = 0;
    SdkClients clients{scratch.path(), program, program, [&](const QUrl& url) {
                           ++opened;
                           check(url.host() == "auth.openai.com",
                                 "Only the official authorization page may be opened");
                           return true;
                       }};
    const auto home = scratch.filePath(service);
    QDir().mkpath(home);
    auto simulate = [&](const QByteArray& value) { remember(home + "/mode", value); };
    auto gate = std::make_shared<std::atomic_bool>(false);
    SdkRequest connect{service, SdkAction::Connect};
    rejects([&] { clients.run(connect, gate, {}); }, "offline");
    gate->store(true);
    const bool chat = service == "chatgpt";
    if (chat) {
        simulate("unsafe");
        rejects([&] { clients.run(connect, gate, {}); }, "sign-in");
        check(opened == 0, "Reject spoofed sign-in pages");
    }
    simulate("out");
    const auto account = clients.run(connect, gate, {});
    check(account.images == chat && opened == int(chat) && creative::validDigest(account.binding) &&
              !account.label.contains("person@example.org"),
          "Verified plan, no personal email in display name");
    SdkRequest draft{service,        SdkAction::Write,    account.binding,
                     "Evening snow", "Write a sentence.", Object{{"type", "object"}}};
    simulate("key");
    rejects([&] { clients.run(draft, gate, {}); }, "subscription");
    check(!QFileInfo::exists(home + "/turn"), "No fallback to an API key");
    simulate("ready");
    auto reply = clients.run(draft, gate, {});
    check(QJsonDocument::fromJson(reply.output).object()["text"] == "Snow falls at dusk.",
          "Final structured output");
    simulate("failed");
    rejects([&] { clients.run(draft, gate, {}); }, "finish");
    simulate("ready");
    auto changed = draft;
    changed.binding = QString(64, '1');
    rejects([&] { clients.run(changed, gate, {}); }, "changed");
    if (chat) {
        auto watched = draft;
        watched.material = "Evening snow, with exhibits";
        watched.model = "gpt-6.3-astra";
        watched.effort = "medium";
        watched.exhibits = {{"Shot 1. The field", "png-data", "wav-data"}, {"Shot 2. The gate", {}, "wav-data"}};
        check(clients.run(watched, gate, {}).heard, "Astra hears the footage");
        simulate("deaf");
        check(!clients.run(watched, gate, {}).heard, "A model without ears is not sent sound");
        simulate("ready");
        watched.exhibits.fill({"Shot", "png-data", {}}, 200);
        rejects([&] { clients.run(watched, gate, {}); }, "at once");
        SdkRequest image{service, SdkAction::Image, account.binding, "Evening snow",
                         "Create one image."};
        simulate("noImages");
        check(!clients.run(connect, gate, {}).images, "Missing image capability is respected");
        rejects([&] { clients.run(image, gate, {}); }, "image");
        for (auto test : {"ready", "saved", "workspace"}) {
            simulate(test);
            check(clients.run(image, gate, {}).output == "png-data", "Retrieve approved image");
        }
        simulate("escape");
        rejects([&] { clients.run(image, gate, {}); }, "image");
        simulate("other");
        rejects([&] { clients.run(draft, gate, {}); }, "changed");
        media::Work cancelled;
        cancelled.cancel();
        rejects([&] { clients.run(draft, gate, cancelled); }, "ancel");
        simulate("wait");
        media::Work running;
        QElapsedTimer timer;
        timer.start();
        std::jthread cancel([&] {
            QThread::msleep(180);
            running.cancel();
        });
        rejects([&] { clients.run(draft, gate, running); }, "ancel");
        check(timer.elapsed() < 4500, "Closing a stalled request stops the child process");
    }
    simulate("ready");
    if (!chat) {
        auto watched = draft;
        watched.exhibits = {{"Shot 1", "png-data", {}}};
        rejects([&] { clients.run(watched, gate, {}); }, "ChatGPT");
        watched.material = "Evening snow, with exhibits";
        watched.exhibits = {{"Earlier notes"}};
        clients.run(watched, gate, {});
    }
    clients.run({service, SdkAction::SignOut}, gate, {});
    check(mode(home) == "out", "Disconnect only the Aureon profile");
    rejects([&] { clients.run(draft, gate, {}); }, "subscription");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 2 && args.last() == "--check-installed") {
        return runTests([] {
            QTemporaryDir fresh;
            auto clients = SdkClients::installed();
            clients.root = fresh.path();
            const auto gate = std::make_shared<std::atomic_bool>(true);
            for (auto name : {"chatgpt", "claude"}) {
                SdkRequest request{name,         SdkAction::Write, {},
                                   "Never sent", "No action.",     Object{{"type", "object"}}};
                rejects([&] { clients.run(request, gate, {}); }, "subscription");
                std::cout << name << " clean profile correctly requires sign-in\n";
            }
        });
    }
    if (args.size() > 1) {
        check(!qEnvironmentVariableIsSet("OPENAI_API_KEY") &&
                  !qEnvironmentVariableIsSet("ANTHROPIC_API_KEY") &&
                  !qEnvironmentVariableIsSet("CLAUDE_CODE_OAUTH_TOKEN") &&
                  !args.join(" ").contains("Evening snow"),
              "No inherited developer secrets or user text on command lines");
        return args.contains("app-server") ? codex(args) : claude(args);
    }
    return runTests([] {
        qputenv("OPENAI_API_KEY", "not-a-credential");
        qputenv("ANTHROPIC_API_KEY", "not-a-credential");
        qputenv("CLAUDE_CODE_OAUTH_TOKEN", "not-a-credential");
        exercise("chatgpt");
        exercise("claude");
    });
}

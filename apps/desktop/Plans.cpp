#include "Film.hpp"
#include "Studio.hpp"
#include "media/Codec.hpp"
#include "providers/FalCatalog.hpp"
#include <QJsonDocument>
#include <algorithm>

namespace aureon::desktop {
using namespace providers;
using media::ensure;
namespace {
struct Assistant {
    QString id, name, client, install, app;
};
const QList<Assistant> assistants{
    {"chatgpt", "ChatGPT", "Codex", "https://developers.openai.com/codex/quickstart/",
     "https://chatgpt.com/"},
    {"claude", "Claude", "Claude Code", "https://code.claude.com/docs/en/quickstart",
     "https://claude.ai/new"},
    {"gemini", "Gemini", {}, {}, "https://gemini.google.com/app"}};
QString planKey(const QString& id) {
    return "connection/plans/" + id;
}
QString manualKey(const QString& id) {
    return "connection/browser/" + id;
}
QString preference(const QString& task) {
    return "connection/preferred/" + task;
}
const QString liveMotion = QStringLiteral("connection/live/motion");
bool listed(const QVariantList& options, const QString& id) {
    return std::ranges::any_of(options,
                               [&](const QVariant& value) { return value.toMap()["id"] == id; });
}
} // namespace

QVariantList Film::videoProviders() const {
    QVariantList list;
    for (const auto& provider : videoServices()) {
        QStringList models, allModels;
        for (const auto& r : catalog()) {
            if (r.service != provider.service || r.task != Task::Motion)
                continue;
            const int elo = modelElo(r);
            allModels << r.name + (elo ? QString(" · Elo %1").arg(elo) : " · Unrated");
            if (!r.minRefs)
                models << r.name;
        }
        list.append(QVariantMap{{"id", provider.id},
                                {"name", provider.name},
                                {"modelNames", allModels},
                                {"models", models.mid(0, 3).join(" · ")},
                                {"portal", provider.portal},
                                {"instructions", provider.instructions},
                                {"broker", provider.origin.isEmpty()}});
    }
    return list;
}
QVariantList Film::videoCatalog() const {
    return modelCatalog(Task::Motion);
}
QVariantList Film::imageCatalog() const {
    return modelCatalog(Task::Image);
}
QVariantList Film::modelCatalog(Task task) const {
    QVariantList options;
    for (const auto& r : catalog()) {
        const auto* service = videoService(r.service);
        if (!service || r.task != task)
            continue;
        QString duration;
        if (task == Task::Image)
            duration = "1 image";
        else if (r.durationStep() == 1)
            duration = QString("%1–%2 s").arg(r.minSeconds).arg(r.maxSeconds);
        else {
            QStringList lengths;
            for (int i = r.minSeconds; i <= r.maxSeconds; ++i)
                if (validDuration(r, i))
                    lengths << QString::number(i);
            duration = lengths.join("/") + " s";
        }
        QString inputs = "Text only";
        if (r.referenceMode == ReferenceMode::References)
            inputs = QString("%1–%2 references · new scene").arg(r.minRefs).arg(r.maxRefs);
        else if (r.referenceMode == ReferenceMode::StartFrame)
            inputs = r.maxRefs > 1 ? "Start & end frames" : "Start frame · animates still";
        Request sample;
        sample.route = r.id;
        sample.seconds = 1;
        const auto cost = quote(sample);
        const auto unit = task == Task::Image ? "/image" : r.unit == "second" ? "/s" : "/clip";
        options << QVariantMap{{"id", r.id},
                               {"service", service->id},
                               {"provider", service->name},
                               {"name", r.name},
                               {"duration", duration},
                               {"elo", modelElo(r)},
                               {"endpoint", r.endpoint},
                               {"format", r.format},
                               {"referenceMode", referenceModeName(r.referenceMode)},
                               {"aspectRatios", r.aspectRatios},
                               {"minimumImages", r.minRefs},
                               {"maximumImages", r.maxRefs},
                               {"inputs", inputs},
                               {"audio", r.audioToggle()},
                               {"linked", connections.connected(r.service)},
                               {"ready", available(r)},
                               {"known", r.unitCost >= 0},
                               {"rate", cost < 0 ? QString("Unpriced") : amount(cost) + unit}};
    }
    return options;
}
QVariantMap Film::savedPlan(const QString& id) const {
    if (id != "chatgpt" && id != "claude")
        return {};
    const auto info = editor.settings.value(planKey(id)).toMap();
    if (!creative::validDigest(info["binding"].toString()))
        return {};
    return info;
}
QVariantList Film::subscriptions() const {
    QVariantList options;
    for (const auto& assistant : assistants) {
        const auto& id = assistant.id;
        const auto saved = savedPlan(id);
        const auto& clients = runtime->clients;
        const auto executable = id == "chatgpt"  ? clients.codex
                                : id == "claude" ? clients.claude
                                                 : QString();
        options.append(QVariantMap{{"id", id},
                                   {"name", assistant.name},
                                   {"client", assistant.client},
                                   {"install", assistant.install},
                                   {"app", assistant.app},
                                   {"installed", !executable.isEmpty()},
                                   {"connected", !saved.isEmpty()},
                                   {"images", saved["images"].toBool()},
                                   {"label", saved["label"].toString()},
                                   {"manual", editor.settings.value(manualKey(id), false).toBool()}});
    }
    return options;
}
QVariantList Film::writers() const {
    QVariantList list;
    auto add = [&](const QString& id, const QString& name) {
        list.append(QVariantMap{{"id", id}, {"name", name}});
    };
    add("quick", "Quick plan · no AI");
#ifdef Q_OS_MACOS
    add("apple", "Apple Intelligence · on device");
#endif
    add("ollama", "Ollama · local server");
    for (const auto& value : subscriptions()) {
        const auto info = value.toMap();
        const auto id = info["id"].toString();
        if (online() && info["connected"].toBool() && info["installed"].toBool())
            add(id, info["label"].toString());
        if (info["manual"].toBool())
            add("web." + id, info["name"].toString() + " · copy & paste");
    }
    return list;
}
bool Film::available(const Route& r) const {
    if (!r.remote())
        return true;
    if (!online())
        return false;
    if (r.subscription())
        return !runtime->clients.codex.isEmpty() && savedPlan("chatgpt")["images"].toBool();
    return connections.connected(r.service);
}
QVariantMap Film::defaults() const {
    QVariantMap result;
    for (const auto& task : QStringList{"writer", "motion", "image", "sound"}) {
        const auto options = task == "writer" ? writers() : choices(task);
        const auto id = livePreferences.value(task, editor.settings.value(preference(task)).toString());
        if (listed(options, id))
            result[task] = id;
        else if (const auto best = task == "motion" ? bestVideo() : QString(); listed(options, best))
            result[task] = best;
        else if (!options.empty())
            result[task] = options.first().toMap()["id"];
    }
    return result;
}
QVariantMap Film::referenceRoute() const {
    const auto activeId = defaults()["motion"].toString();
    const auto activeService = activeId.isEmpty() ? Service::Local : route(activeId).service;
    const Route* remoteMatch = nullptr;
    const Route* sameProvider = nullptr;
    for (const auto& r : catalog()) {
        if (r.task != Task::Motion || r.referenceMode != ReferenceMode::References || !available(r))
            continue;
        if (r.remote() && r.service == activeService && !sameProvider)
            sameProvider = &r;
        if (r.remote() && !remoteMatch)
            remoteMatch = &r;
    }
    const auto& chosen = sameProvider ? *sameProvider : remoteMatch ? *remoteMatch : route("local.story");
    return {{"id", chosen.id},
            {"name", chosen.name},
            {"provider", serviceName(chosen.service)},
            {"local", !chosen.remote()}};
}
void Film::prefer(const QString& task, const QString& model) {
    if (!QStringList{"writer", "motion", "image", "sound"}.contains(task))
        return;
    // A key can be saved without authorizing network traffic. Remember the model selected
    // in the library, but keep defaults() on an available route until the user reconnects.
    const bool savedModel = (task == "motion" || task == "image") && !online() &&
                            std::ranges::any_of(catalog(), [&](const Route& r) {
                                return r.id == model &&
                                       r.task == (task == "motion" ? Task::Motion : Task::Image) &&
                                       r.api() && connections.connected(r.service);
                            });
    if (!savedModel && !listed(task == "writer" ? writers() : choices(task), model))
        return;
    if (task == "motion" && route(model).remote() && route(model).maxRefs && textPlan())
        editor.settings.setValue("textPlan/" + budgetKey(), false);
    if (falInputs.contains(model)) {
        livePreferences.insert(task, model);
        if (task == "motion")
            editor.settings.setValue(liveMotion,
                                     QVariantMap{{"id", model}, {"input", falInputs.value(model)}});
    } else {
        if (task == "motion")
            editor.settings.remove(liveMotion);
        if (!livePreferences.remove(task) && editor.settings.value(preference(task)) == model)
            return;
        editor.settings.setValue(preference(task), model);
    }
    emit connectionsChanged();
}
// Elo compares models on one task, so rank only the ones that can start from words.
QString Film::bestVideo() const {
    const Route* best = nullptr;
    for (const auto& r : catalog())
        if (r.api() && r.task == Task::Motion && !r.minRefs && connections.connected(r.service) &&
            (!best || modelElo(r) > modelElo(*best)))
            best = &r;
    return best ? best->id : QString();
}
// The first video account starts on the best model. Later accounts never replace a model in use.
void Film::useBestVideo(bool first) {
    const auto saved = editor.settings.value(preference("motion")).toString();
    if (const auto best = bestVideo();
        !best.isEmpty() && (saved.isEmpty() || (first && saved.startsWith("local."))))
        editor.settings.setValue(preference("motion"), best);
    connectionsUpdated();
}
// A video model from the online catalog is remembered with its inputs, like any other choice.
void Film::restoreLiveModels() {
    const auto saved = editor.settings.value(liveMotion).toMap();
    const auto id = saved["id"].toString(), input = saved["input"].toString();
    const auto* live = liveFalRoute(id);
    if (!live || live->task != Task::Motion ||
        !falInputIssue(QJsonDocument::fromJson(input.toUtf8()).object()).isEmpty())
        return;
    falInputs.insert(id, input);
    livePreferences.insert("motion", id);
}
bool Film::setupNeeded() const {
    if (editor.settings.value("connection/walkthrough", false).toBool())
        return false;
    const bool video = std::ranges::any_of(
        videoServices(), [this](const auto& info) { return connections.connected(info.service); });
    const bool writer = std::ranges::any_of(subscriptions(), [](const QVariant& row) {
        auto entry = row.toMap();
        return entry["connected"].toBool() || entry["manual"].toBool();
    });
    return !video || !writer;
}
void Film::finishSetup() {
    editor.settings.setValue("connection/walkthrough", true);
    emit connectionsChanged();
}
void Film::connectionsUpdated() {
    discardReview();
    discardWriting();
    editor.settings.sync();
    if (editor.settings.status() != QSettings::NoError)
        editor.fail("Couldn’t save connection preferences on this device.");
    emit connectionsChanged();
}
void Film::refreshClients() {
    if (editor.busy() || working())
        return;
    runtime->clients = SdkClients::installed();
    emit connectionsChanged();
}
void Film::connectPlan(const QString& service) {
    if (editor.busy() || working())
        return;
    if (!online())
        return editor.fail("Allow connections to sign in.");
    if (service != "chatgpt" && service != "claude")
        return editor.fail("Choose ChatGPT or Claude. Gemini can open in your browser.");
    editor.run(
        "Check your browser to sign in", true,
        [this, service, backend = runtime](Workspace&, const media::Work& work) {
            const auto account =
                backend->clients.run({service, SdkAction::Connect}, backend->gate, work);
            work.check();
            return [this, service, account] {
                const auto firstLink = savedPlan(service).isEmpty();
                editor.settings.setValue(planKey(service), QVariantMap{{"binding", account.binding},
                                                                       {"label", account.label},
                                                                       {"images", account.images}});
                if (firstLink)
                    editor.settings.setValue(preference("writer"), service);
                if (firstLink && account.images)
                    editor.settings.setValue(preference("image"), "chatgpt.image");
                connectionsUpdated();
            };
        },
        false);
}
void Film::disconnectPlan(const QString& service) {
    if (editor.busy() || working() || savedPlan(service).isEmpty())
        return;
    editor.settings.remove(planKey(service));
    connectionsUpdated();
    if (!online())
        return;
    editor.run(
        "Signing out of this connection", false,
        [backend = runtime, service](Workspace&, const media::Work& work) -> Studio::Finish {
            try {
                backend->clients.run({service, SdkAction::SignOut}, backend->gate, work);
            } catch (const std::exception&) {
                throw std::runtime_error("Removed from Aureon. The provider couldn’t confirm sign-out. "
                                         "Manage sessions in the provider’s account settings.");
            }
            return [] {};
        },
        false);
}
void Film::setHandoff(const QString& service, bool enabled) {
    if (std::ranges::find(assistants, service, &Assistant::id) == assistants.end())
        return;
    editor.settings.setValue(manualKey(service), enabled);
    if (enabled)
        editor.settings.setValue(preference("writer"), "web." + service);
    connectionsUpdated();
}
} // namespace aureon::desktop

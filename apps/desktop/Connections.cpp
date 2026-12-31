#include "Film.hpp"
#include "Studio.hpp"
#include "media/Codec.hpp"
#include "providers/FalCatalog.hpp"
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
using namespace providers;
using media::ensure;
namespace {
Money toMoney(double value) {
    ensure(std::isfinite(value) && value >= 0. && value <= 100000.,
           "Enter a budget from 0 to 100,000 USD.");
    return qRound64(value * 1000000.);
}
} // namespace

QString Film::budgetKey() const {
    return "limits/" + (editor.state ? QString::fromStdString(editor.state->view.id) : "default");
}
Money Film::limit() const {
    return editor.settings.value(budgetKey(), 0).toLongLong();
}
double Film::budget() const {
    return limit() < 0 ? -1 : limit() / 1e6;
}
bool Film::autoLevelAudio() const {
    return editor.settings.value("audio/autoLevelGenerated", true).toBool();
}
void Film::setAutoLevelAudio(bool enabled) {
    if (autoLevelAudio() == enabled)
        return;
    editor.settings.setValue("audio/autoLevelGenerated", enabled);
    emit connectionsChanged();
}
void Film::setBudget(double dollars) {
    try {
        Money value = dollars == -1 ? -1 : toMoney(dollars);
        if (limit() == value)
            return;
        discardReview();
        editor.settings.setValue(budgetKey(), value);
        revokeUnsent();
        emit connectionsChanged();
        emit jobsChanged();
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
QVariantMap Film::orderTerms(const providers::Route& r, providers::Money total, QString issue, bool sends) const {
    const auto held = queue.exposure();
    const auto needed = held.settled + held.reserved + total;
    const bool blocked = r.api() && total > 0 && limit() >= 0 && (held.unknown || needed > limit());
    if (issue.isEmpty()) {
        if (!queue.issue.isEmpty())
            issue = queue.issue;
        else if (sends && !available(r))
            issue = "Connect fal in Connections first.";
        else if (blocked)
            issue = held.unknown   ? QString("An earlier request has no known price, so your project limit blocks this one.")
                    : limit() == 0 ? QString("Your project limit is $0. Raise it to cover this.")
                                   : QString("This is over your project limit of %1.").arg(providers::amount(limit()));
    }
    const auto cents = std::max<providers::Money>(25, (needed + 9999) / 10000);
    return {{"price", providers::amount(total)}, {"cost", total}, {"issue", issue}, {"suggestedLimit", blocked && !held.unknown ? double(cents) / 100. : 0.},
            {"account", r.remote() && available(r) ? connections.get(r.service).name : QString()}};
}
QVariantMap Film::spending() const {
    const auto values = queue.exposure();
    return {{"settled", values.settled ? amount(values.settled) : QString("$0.00")},
            {"reserved", values.reserved ? amount(values.reserved) : QString("$0.00")},
            {"unknown", values.unknown},
            {"limit", limit() < 0    ? "No app limit"
                      : limit() == 0 ? "$0"
                                     : amount(limit())}};
}
bool Film::pendingRemote() const {
    for (const auto& job : queue.entries)
        if (!terminal(job.phase) && job.online())
            return true;
    return false;
}
void Film::setOnline(bool enabled) {
    if (online() == enabled)
        return;
    discardReview();
    discardWriting();
    editor.settings.setValue("connection/online", enabled);
    runtime->gate->store(enabled);
    if (!enabled) {
        revokeUnsent();
        idle(generation, [this] { pauseOffline(); });
    }
    emit connectionsChanged();
    if (!enabled && pendingRemote())
        emit editor.notice("Offline. A submitted job may still finish and incur charges.");
}
void Film::saveConnection(const QString& provider, const QString& name, const QString& host,
                          const QString& token) {
    if (editor.busy() || working())
        return;
    try {
        auto connection = connections.prepare(provider, name, host);
        auto secret = token.trimmed().toUtf8();
        ensure(!secret.isEmpty() && secret.size() <= 2048 &&
                   std::ranges::all_of(secret, [](unsigned char c) { return c > 32 && c < 127; }),
               "Paste only the key or token, without spaces, a label or line breaks.");
        if (connection.service == Service::Higgsfield)
            ensure(!secret.contains(':') && secret.size() >= 32,
                   "Use your scoped broker token, never the Higgsfield key pair.");
        discardReview();
        editor.run(
            "Saving in credential vault", false,
            [this, connection, secret = std::move(secret)](Workspace&, const media::Work&) {
                runtime->vault->save(connection.identity, secret);
                return [this, connection] {
                    try {
                        const bool first = bestVideo().isEmpty();
                        connections.remember(connection);
                        useBestVideo(first);
                        emit connectionSaved(videoService(connection.service)->id, connection.name);
                    } catch (const std::exception& e) {
                        editor.fail(e.what());
                    }
                };
            },
            false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::removeConnection(const QString& provider, const QString& name) {
    if (editor.busy() || working())
        return;
    try {
        auto item = connections.get(Connections::parse(provider), name);
        discardReview();
        editor.run(
            "Removing connection", false,
            [this, item](Workspace&, const media::Work&) {
                runtime->vault->remove(item.identity);
                return [this, item] {
                    try {
                        connections.forget(item.service, item.name);
                        connectionsUpdated();
                    } catch (const std::exception& e) {
                        editor.fail(e.what());
                    }
                };
            },
            false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::selectAccount(const QString& provider, const QString& name) {
    if (working())
        return;
    try {
        discardReview();
        const auto service = Connections::parse(provider);
        connections.select(service, name);
        useBestVideo(false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::bindAccount(Request& q) const {
    const auto& r = route(q.route);
    if (!r.remote())
        return;
    ensure(online(), "Aureon is offline. Enable online connections first.");
    if (r.subscription()) {
        const auto plan = savedPlan("chatgpt");
        ensure(plan["images"].toBool(), "Connect ChatGPT with image generation in Connections first.");
        q.account = plan["label"].toString();
        q.binding = plan["binding"].toString();
        return;
    }
    if (liveFalRoute(q.route) && q.model.isEmpty())
        q.model = falInputs.value(q.route);
    auto account = connections.get(r.service);
    q.account = account.name;
    q.binding = account.binding();
}
QString Film::conflict(const Request& q) const {
    auto issue = explain(q);
    if (!issue.isEmpty())
        return issue;
    const auto& r = route(q.route);
    if (!r.remote())
        return {};
    if (!online())
        return "Aureon is offline.";
    if (r.subscription()) {
        const auto plan = savedPlan("chatgpt");
        if (!plan["images"].toBool() || plan["binding"].toString() != q.binding)
            return "Reconnect ChatGPT and review this image again.";
        return {};
    }
    if (!connections.connected(r.service) || connections.get(r.service).binding() != q.binding)
        return "The account changed. Review the request again.";
    const auto reserved = queue.exposure();
    if (limit() >= 0) {
        if (quote(q) < 0 || reserved.unknown)
            return "Price unknown. An active spending limit blocks this request.";
        if (reserved.settled + reserved.reserved + quote(q) > limit())
            return "This request exceeds the project spending limit. Review Connections.";
    }
    return {};
}
void Film::fetchFalPage(const QString& category, const QString& cursor) {
    static const QStringList categories{"text-to-video", "image-to-video", "text-to-image",
                                        "image-to-image"};
    if (!online() || editor.busy() || !categories.contains(category) || cursor.size() > 1024)
        return;
    QUrl url("https://api.fal.ai/v1/models");
    QUrlQuery query{{"category", category}, {"status", "active"}, {"limit", "100"}};
    if (!cursor.isEmpty())
        query.addQueryItem("cursor", cursor);
    url.setQuery(query);
    editor.run(
        "Reading fal models", true,
        [this, backend = runtime, url, category, cursor](Workspace&, const media::Work& work) {
            const auto reply = backend->wire(Packet{url, "GET", {}, {}}, work);
            work.check();
            ensure(reply.status != 429, "fal rate limit reached. Wait a minute, then retry this page.");
            const auto page = QJsonDocument::fromJson(reply.body).object();
            ensure(reply.status == 200 && page["models"].isArray() && page["has_more"].isBool(),
                   "Couldn’t load the fal catalog. Try again later.");
            const auto next = page["has_more"].toBool() ? page["next_cursor"].toString() : QString();
            ensure(!page["has_more"].toBool() ||
                       (!next.isEmpty() && next != cursor && next.size() <= 1024),
                   "fal returned an invalid catalog cursor.");
            QVariantList models;
            for (const QJsonValue value : page["models"].toArray()) {
                const auto meta = value["metadata"].toObject();
                const auto endpoint = value["endpoint_id"].toString();
                if (meta["status"] != "active" || meta["category"] != category ||
                    !validFalEndpoint(endpoint))
                    continue;
                models.append(QVariantMap{{"endpoint", endpoint},
                                          {"elo", falElo(endpoint)},
                                          {"name", meta["display_name"].toString(endpoint)}});
            }
            return [this, category, models, next] {
                for (const auto& item : models)
                    falEndpoints.insert(item.toMap()["endpoint"].toString(), category);
                emit falPage(category, models, next);
            };
        },
        false);
}
void Film::prepareFalModel(const QString& endpoint, const QString& category) {
    if (!online() || editor.busy() || category.isEmpty() || falEndpoints.value(endpoint) != category)
        return;
    preparedEndpoint.clear();
    QUrl url("https://api.fal.ai/v1/models");
    url.setQuery(QUrlQuery{{"endpoint_id", endpoint}, {"expand", "openapi-3.0"}});
    editor.run(
        "Reading fal inputs", true,
        [this, backend = runtime, url, category, endpoint](Workspace&, const media::Work& work) {
            const auto reply = backend->wire(Packet{url, "GET", {}, {}}, work);
            work.check();
            const auto model =
                QJsonDocument::fromJson(reply.body).object()["models"].toArray().at(0).toObject();
            const auto schema = reply.status == 200 && model["endpoint_id"] == endpoint
                                    ? falInputSchema(model["openapi"].toObject())
                                    : QJsonObject{};
            auto input = falDefaults(schema, category);
            if (input.isEmpty())
                input["prompt"] = "$prompt";
            const auto fields = schema["properties"].toObject().keys();
            const auto required = schema["required"].toArray().toVariantList();
            return [this, endpoint, input, fields, required] {
                preparedEndpoint = endpoint;
                requiredFields.clear();
                for (const auto& name : required)
                    requiredFields << name.toString();
                auto current = input;
                for (auto it = falInputs.cbegin(); it != falInputs.cend(); ++it)
                    if (route(it.key()).endpoint == endpoint)
                        current = QJsonDocument::fromJson(it.value().toUtf8()).object();
                emit falPrepared(endpoint, QString::fromUtf8(QJsonDocument(current).toJson()), fields,
                                 requiredFields);
            };
        },
        false);
}
QVariantMap Film::configureFalModel(const QString& endpoint, const QString& input) {
    if (!online() || !falEndpoints.contains(endpoint) || preparedEndpoint != endpoint)
        return {{"error", "Reopen this model in the online catalog."}};
    const auto fields = QJsonDocument::fromJson(input.toUtf8()).object();
    if (const auto error = falInputIssue(fields); !error.isEmpty())
        return {{"error", error}};
    for (const auto& name : requiredFields) {
        const auto value = fields.value(name);
        if (value.isNull() || value.isUndefined() ||
            (value.isString() && value.toString().trimmed().isEmpty()))
            return {{"error", "Supply the required field " + name + "."}};
    }
    const auto task = falEndpoints[endpoint].endsWith("-video") ? Task::Motion : Task::Image;
    const auto id = liveFalId(endpoint, task, fields);
    discardReview();
    for (auto it = falInputs.begin(); it != falInputs.end();) {
        if (route(it.key()).endpoint == endpoint && it.key() != id)
            it = falInputs.erase(it);
        else
            ++it;
    }
    falInputs.insert(id, QString::fromUtf8(QJsonDocument(fields).toJson(QJsonDocument::Compact)));
    emit connectionsChanged();
    return {{"id", id}, {"linked", connections.connected(Service::Fal)}};
}
void Film::checkConnection(const QString& provider, const QString& name) {
    if (editor.busy() || working())
        return;
    try {
        ensure(online(), "Allow connections before checking a key.");
        const auto item = connections.get(Connections::parse(provider), name);
        editor.run(
            "Checking " + serviceName(item.service) + " access", true,
            [this, item, provider, backend = runtime](Workspace&, const media::Work& work) {
                Remote remote(item, backend->vault->read(item.identity), backend->gate, backend->wire);
                remote.checkAccount(work);
                work.check();
                return [this, provider, item] { emit connectionChecked(provider, item.name); };
            },
            false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::confirmCharge(const QString& id, double dollars) {
    if (working())
        return;
    changeJobs([id, dollars](Jobs& ledger) { ledger.settle(id, toMoney(dollars)); });
}
void Film::checkReceipt(const QString& id, const QString& remote) {
    if (working() || editor.busy() || !online() || editor.readOnly())
        return editor.fail("Enable connections and finish the current operation first.");
    try {
        ensure(queue.issue.isEmpty(), queue.issue);
        const auto receipt = remote.trimmed();
        // Check the candidate without replacing an uncertain transaction. A typo, lost connection
        // or wrong account must leave the original reservation and recovery action intact.
        auto proposal = queue;
        proposal.reconcile(id, receipt);
        running[id].proposedReceipt = receipt;
        emit jobsChanged();
        nextRemote(id, Step::Inspect);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}

void Film::pauseOffline() {
    if (online() || !queue.issue.isEmpty())
        return;
    QStringList paused;
    for (auto task = running.begin(); task != running.end(); ++task) {
        const auto& job = queue.at(task.key());
        if (task->inFlight || job.remote.isEmpty() || terminal(job.phase))
            continue;
        task->timer = ++nextTimer;
        paused << job.id;
    }
    if (paused.isEmpty())
        return;
    changeJobs(
        [paused](Jobs& jobs) {
            for (const auto& id : paused)
                jobs.pause(id, "Offline. Reconnect and resume to check the saved request.");
        },
        [this, paused] {
            for (const auto& id : paused)
                running.remove(id);
            emit jobsChanged();
            dispatch();
        });
}

void Film::schedule(const QString& id, int seconds) {
    auto current = running.find(id);
    if (current == running.end())
        return;
    if (!online())
        return pauseOffline();
    const auto token = current->timer = ++nextTimer;
    if (queue.at(id).cancel && !current->cancelSent && online())
        return nextRemote(id, Step::Cancel);
    const auto service = route(queue.at(id).request.route).service;
    const auto ms = qBound(videoService(service)->pollSeconds, seconds, 86400) * 1000 +
                    QRandomGenerator::global()->bounded(220);
    QTimer::singleShot(ms, this, [this, token, id] {
        idle(generation, [this, token, id] {
            if (running.contains(id) && running.value(id).timer == token)
                nextRemote(id, Step::Inspect);
        });
    });
}
void Film::nextRemote(const QString& id, Step step, const QUrl& download) {
    auto current = running.find(id);
    if (current == running.end() || current->inFlight)
        return;
    auto item = queue.at(id);
    if (!current->proposedReceipt.isEmpty())
        item.remote = current->proposedReceipt;
    const Workload input{folder, item, current->maySubmit, autoLevelAudio()};
    Connection account;
    try {
        ensure(online(), "Offline. Resume after enabling the connection.");
        account = connections.get(route(item.request.route).service, item.request.account);
        ensure(account.binding() == item.request.binding,
               "Reconnect the account used for the original request.");
    } catch (const std::exception& ex) {
        const auto message = QString::fromUtf8(ex.what());
        idle(generation, [this, id, step, message] {
            response(id, step, {step == Step::Submit ? Event::Failed : Event::Paused, {}, {}, message},
                     {});
        });
        return;
    }
    current->inFlight = true;
    if (step == Step::Cancel)
        current->cancelSent = true;
    producers.start([this, backend = runtime, input, account, step, download, work = current->work,
                     epoch = generation, engine = editor.mediaEngine()] {
        Update state{Event::Failed};
        Result result;
        try {
            auto secret = backend->vault->read(account.identity);
            Remote remote(account, secret, backend->gate, backend->wire);
            switch (step) {
            case Step::Submit:
                state = remote.submit(input, work);
                break;
            case Step::Inspect:
                state = remote.inspect(input, work);
                break;
            case Step::Cancel:
                state = remote.cancel(input, work);
                break;
            case Step::Download:
                result = remote.download(input, download, engine, work);
                state = {Event::Complete};
                break;
            }
        } catch (const std::exception& e) {
            const auto stage = step == Step::Download  ? "Downloading or importing the result"
                               : step == Step::Inspect ? "Checking status"
                               : step == Step::Cancel  ? "Checking cancellation"
                                                       : "Preparing the request";
            state = {step == Step::Submit ? Event::Failed : Event::Paused,
                     {},
                     {},
                     QString("%1 failed. %2").arg(stage, QString::fromUtf8(e.what()))};
        }
        QMetaObject::invokeMethod(this, [this, epoch, step, id = input.job.id, state, result] {
            idle(epoch, [this, step, id, state, result] { response(id, step, state, result); });
        });
    });
}
void Film::response(const QString& id, Step step, const Update& reply, Result result) {
    auto current = running.find(id);
    if (current == running.end())
        return;
    current->inFlight = false;
    if (!current->proposedReceipt.isEmpty()) {
        if (reply.kind == Event::Paused || reply.kind == Event::Retry ||
            reply.kind == Event::Uncertain) {
            endTask(id);
            return editor.fail(
                "Couldn’t verify this request ID. Check it in your provider history and try again. "
                "No new generation was submitted.");
        }
        const auto receipt = current->proposedReceipt;
        current->proposedReceipt.clear();
        return changeJobs([id, receipt](Jobs& jobs) { jobs.reconcile(id, receipt); },
                          [this, id, reply] { response(id, Step::Inspect, reply, {}); });
    }
    if (step == Step::Download && reply.kind == Event::Complete)
        return finishLocal(id, result, {});
    if (reply.kind == Event::Retry && online() && ++current->retries <= 8) {
        const int delay = std::max(reply.delay, 1 << std::min(current->retries, 6));
        return schedule(id, delay);
    }
    current->retries = 0;
    if (reply.kind == Event::Queued && step == Step::Inspect && online())
        return schedule(id, std::min(10, ++running[id].backoff));
    auto kind = reply.kind;
    if (kind == Event::Retry)
        kind = Event::Paused;
    if (!online() && step != Step::Submit && (kind == Event::Running || kind == Event::Queued))
        kind = Event::Paused;
    changeJobs(
        [=](Jobs& tasks) {
            switch (kind) {
            case Event::Queued:
                tasks.acknowledge(id, reply.remote);
                break;
            case Event::Running:
                tasks.running(id);
                break;
            case Event::Complete:
                tasks.downloading(id);
                break;
            case Event::Cancelled:
                tasks.cancelled(id);
                break;
            case Event::Failed:
                tasks.fail(id, reply.message);
                break;
            case Event::Uncertain:
                tasks.uncertain(id);
                break;
            case Event::Paused:
                tasks.pause(id, reply.message.isEmpty()
                                    ? "Connection interrupted. Resume to check this job."
                                    : reply.message);
                break;
            case Event::Retry:
                break;
            }
        },
        [this, id, kind, reply, step] {
            if (kind == Event::Complete)
                return nextRemote(id, Step::Download, reply.url);
            if (kind == Event::Queued || kind == Event::Running)
                return schedule(id, std::min(10, ++running[id].backoff));
            const bool declinedImage =
                step == Step::Inspect && kind == Event::Failed && queue.at(id).request.picture();
            endTask(id, kind != Event::Cancelled && !declinedImage);
            if (kind == Event::Cancelled)
                emit editor.notice("Cancellation confirmed");
            else
                emit editor.notice(queue.at(id).request.title + " · " + jobGuidance(queue.at(id)));
        });
}
} // namespace aureon::desktop

#include "Checks.hpp"
#include "Talker.hpp"
#include "creative/Artwork.hpp"
#include "creative/LocalMedia.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/ShotWords.hpp"
#include "media/Codec.hpp"
#include "media/Voice.hpp"
#include "providers/Connections.hpp"
#include "providers/FalCatalog.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
using namespace aureon;
using namespace aureon::providers;
namespace {
Reply json(int status, const QJsonObject& obj) {
    return {status, QJsonDocument(obj).toJson(QJsonDocument::Compact), 0};
}
struct Scripted {
    QList<Packet> received;
    QList<Reply> replies;
    Wire wire() {
        return [this](const Packet& packet, const media::Work&) {
            received.append(packet);
            check(!replies.empty(), "No unexpected network traffic");
            return replies.takeFirst();
        };
    }
    QJsonObject body(int index) const {
        return QJsonDocument::fromJson(received.at(index).body).object();
    }
};
Connection account(Service service) {
    return {service, "Sandbox",
            service == Service::Fal ? QUrl("https://queue.fal.run") : QUrl("https://broker.example.org"),
            creative::fresh()};
}
Workload input(const Connection& connection, const QString& routeName, const QString& folder = {}) {
    Request q;
    q.route = routeName;
    q.title = "Storm";
    q.prompt = "Distant storm";
    q.seconds = 5;
    q.account = connection.name;
    q.binding = connection.binding();
    Jobs jobs;
    auto id = jobs.approve(q, digest(q), -1);
    jobs.begin(id);
    return {folder, jobs.at(id)};
}
void bind(Workload& w) {
    w.job.seal = digest(w.job.request);
}
QByteArray dummy() {
    return QUuid::createUuid().toByteArray(QUuid::Id128);
}
void modelLimits() {
    for (const auto& r : catalog()) {
        if (r.task != Task::Motion)
            continue;
        check(r.durationStep() >= 1 && r.promptLimit() > 0, "Describe the supported controls");
        Request q;
        q.route = r.id;
        q.prompt = "Do not move the camera. Cloud shadows pass over the road.";
        q.account = "Example";
        q.binding = QString(64, 'a');
        for (int i = 0; i < r.minRefs; ++i)
            q.references.append({creative::fresh(), creative::fresh(), "Front", QString(64, 'd')});
        for (int sec = r.minSeconds - 1; sec <= r.maxSeconds + 1; ++sec) {
            q.seconds = sec;
            const bool allowed = sec >= r.minSeconds && sec <= r.maxSeconds &&
                                 (sec - r.minSeconds) % r.durationStep() == 0;
            check(validDuration(r, sec) == allowed && explain(q).isEmpty() == allowed,
                  "The planning and submission durations agree for " + r.id.toStdString());
        }
        q.seconds = r.minSeconds;
        q.nativeAudio = true;
        check(explain(q).isEmpty() == r.audioToggle(), "The audio switch reflects adapter support");
        q.nativeAudio = false;
        q.prompt = QString(r.promptLimit(), 'x');
        check(explain(q).isEmpty(), "Maximum prompt length accepted intact");
        q.prompt += 'x';
        check(!explain(q).isEmpty(), "A longer prompt is rejected instead of clipped");
    }
    check(route("fal.ltx").durationStep() == 2 && route("replicate.seedance").durationStep() == 5 &&
              route("runway.gen45").promptLimit() == 1000,
          "Expose service-specific durations and text limits");
    creative::Book book;
    const auto actor = book.addAsset("Character", "River", "Wide shot. Turnaround.");
    book.approve(book.offer(actor, "Front", QString(64, 'd'), "Test"));
    const auto prompt = QString("Locked camera. @River.front steps left. Crisp daylight. Hold still.");
    const auto pins = book.resolve(prompt);
    book.describeAsset(actor, "River Song", "Wide shot. Turnaround.");
    const auto outbound = expand(prompt, book, pins);
    check(outbound.contains("Locked camera. River Song steps left. Crisp daylight. Hold still.") &&
              !outbound.contains('@') && !outbound.contains("Turnaround") &&
              !outbound.contains("Wide shot"),
          "Preserve the filmmaker's direction and replace internal pins with a real subject name");
    const auto named = QString("River Song walks left. Keep the camera static.");
    check(expand(named + "\n@River.front", book, pins) == named,
          "A generated reference line must not leave a duplicate character or a dangling alias");
    book.approve(book.offer(actor, "Profile", QString(64, 'b'), "Test"));
    book.approve(book.offer(actor, "Back", QString(64, 'a'), "Test"));
    const auto prop = book.addAsset("Prop", "Walking Stick", "Walnut.");
    book.approve(book.offer(prop, "Main", QString(64, 'e'), "Test"));
    const QString group = "Keep exactly one person visible. A scarf reads river@example.org.\n"
                          "@River.front @WalkingStick.main @River.profile @River.back";
    const auto grouped = expand(group, book, book.resolve(group));
    check(
        grouped.startsWith("Keep exactly one person visible. A scarf reads river@example.org.") &&
            grouped.contains("Image 2 depicts Walking Stick") && grouped.contains("same character") &&
            grouped.count("River Song") == 1 && !grouped.contains("Profile") &&
            !grouped.contains("@River") && !grouped.contains("@WalkingStick"),
        "Nonadjacent angles describe one identity without overriding the direction or stripping email");
    const QString list = "Show one person in silhouette.\n@River.front, @River.profile and @River.back.";
    const auto groupedList = expand(list, book, book.resolve(list));
    check(groupedList.count("River Song") == 1 && groupedList.contains("same character"),
          "A manually punctuated list of angles describes the same subject once");

    // Stage 1: ReferenceMode, aspectRatio sealing & validation, and multi-character identity binding
    check(route("fal.wan-reference").referenceMode == ReferenceMode::References &&
              route("higgs.reference").referenceMode == ReferenceMode::References &&
              route("replicate.seedance-reference").referenceMode == ReferenceMode::References &&
              route("local.story").referenceMode == ReferenceMode::References &&
              route("fal.animate").referenceMode == ReferenceMode::StartFrame &&
              route("runway.animate").referenceMode == ReferenceMode::StartFrame &&
              route("higgs.animate").referenceMode == ReferenceMode::StartFrame &&
              route("fal.kling").referenceMode == ReferenceMode::None &&
              route("runway.gen45").referenceMode == ReferenceMode::None,
          "Routes classify reference mode explicitly");

    Request base;
    base.route = "fal.wan-reference";
    base.prompt = "A traveler walks on wet sand.";
    base.seconds = 5;
    base.account = "Example";
    base.binding = QString(64, 'a');
    base.references.append({actor, creative::fresh(), "Front", QString(64, 'd')});
    auto explicit169 = base;
    explicit169.aspectRatio = "16:9";
    check(!description(base).contains("aspectRatio") &&
              !description(explicit169).contains("aspectRatio") &&
              approvalDigest(base, termsFor(base), quote(base)) ==
                  approvalDigest(explicit169, termsFor(explicit169), quote(explicit169)),
          "Default 16:9 omits aspectRatio to preserve legacy approval seals");
    check(parseRequest(description(base)).aspectRatio.isEmpty(),
          "Legacy request parses cleanly without aspectRatio");
    auto vertical = base;
    vertical.aspectRatio = "9:16";
    check(description(vertical)["aspectRatio"] == "9:16" &&
              parseRequest(description(vertical)).aspectRatio == "9:16" &&
              approvalDigest(vertical, termsFor(vertical), quote(vertical)) !=
                  approvalDigest(base, termsFor(base), quote(base)),
          "Non-default aspect ratio is sealed into approval digest");
    auto badRatio = base;
    badRatio.aspectRatio = "3:2";
    check(!explain(badRatio).isEmpty(), "Unknown aspect ratio rejected");
    auto unsupportedRatio = base;
    unsupportedRatio.route = "fal.ltx";
    unsupportedRatio.references.clear();
    unsupportedRatio.seconds = 6;
    unsupportedRatio.aspectRatio = "4:3";
    check(!explain(unsupportedRatio).isEmpty(), "Unsupported route aspect ratio rejected");

    // Multi-character inline Image-slot binding & scene extrapolation
    creative::Book cast;
    const auto alice = cast.addAsset("Character", "Alice", "Red wool coat, short dark hair. Turnaround.");
    cast.approve(cast.offer(alice, "Front", QString(64, 'a'), "Test"));
    const auto bob = cast.addAsset("Character", "Bob", "Yellow raincoat, glasses.");
    cast.approve(cast.offer(bob, "Front", QString(64, 'b'), "Test"));
    const auto pier = cast.addAsset("Set", "Harbor Pier", "Weathered wood, foggy dawn.");
    cast.approve(cast.offer(pier, "Wide", QString(64, 'c'), "Test"));
    const QString twoShot = "@Alice.front hands a lantern to @Bob.front on @HarborPier.wide.";
    const auto twoPins = cast.resolve(twoShot);
    const auto refExpanded = expand(twoShot, cast, twoPins, ReferenceMode::References);
    check(refExpanded.contains("Alice (Image 1)") && refExpanded.contains("Bob (Image 2)") &&
              refExpanded.contains("Harbor Pier (Image 3)") &&
              refExpanded.contains("Image 1: Character reference for Alice (Red wool coat, short dark hair)") &&
              refExpanded.contains("Image 2: Character reference for Bob (Yellow raincoat, glasses)") &&
              refExpanded.contains("Image 3: Environment reference for Harbor Pier (Weathered wood, foggy dawn)") &&
              refExpanded.contains("ignore reference backdrop") && !refExpanded.contains("@Alice") &&
              !refExpanded.contains("@Bob") && !refExpanded.contains("Turnaround") &&
              !refExpanded.contains("Profile"),
          "ReferenceMode::References binds inline Image slots, traits, and scene extrapolation");

    // Single-character ReferenceMode::References MUST still emit reference key (no short-circuit)
    const QString oneShot = "@Alice.front runs along the beach.";
    const auto oneRef = expand(oneShot, cast, cast.resolve(oneShot), ReferenceMode::References);
    check(oneRef.contains("Image 1: Character reference for Alice") &&
              oneRef.contains("ignore reference backdrop") && !oneRef.contains("(Image 1)"),
          "Single-character ReferenceMode::References always includes identity and backdrop key");

    // StartFrame mode keeps single named image clean without duplicating caption
    const auto oneStart = expand(oneShot, cast, cast.resolve(oneShot), ReferenceMode::StartFrame);
    check(oneStart == "Alice runs along the beach.",
          "StartFrame mode preserves clean single-subject prose");
    // Prompt-limit safety trims traits while keeping identity bindings
    const auto tight = expand(twoShot, cast, twoPins, ReferenceMode::References, 220);
    check(tight.contains("Alice (Image 1)") && tight.contains("Bob (Image 2)") &&
              tight.contains("Image 1: Character reference for Alice") &&
              tight.contains("Image 2: Character reference for Bob"),
          "Tight maxChars trims traits while preserving identity slot bindings");
}
void falContract() {
    modelLimits();
    const auto& dynamic = route("fal.live.video.plain/lab/new-model/t2v");
    check(dynamic.endpoint == "lab/new-model/t2v" && dynamic.task == Task::Motion &&
              dynamic.service == Service::Fal && dynamic.unitCost < 0,
          "Live model keeps its own endpoint and unknown price");
    for (const auto& unsafe : {"../other/model", "evil.com//other", "lab/../other", "lab/model?x",
                               "lab/%2e%2e/test", "lab/test#bad"})
        rejects([&] { route(QString("fal.live.video.plain/") + unsafe); }, "unavailable");
    Request qLive;
    qLive.route = dynamic.id;
    qLive.prompt = "Rain";
    qLive.seconds = 5;
    qLive.account = "Studio";
    qLive.binding = QString(64, 'b');
    qLive.model = R"({"prompt":"$prompt","duration":"$seconds","quality":"pro"})";
    check(parseRequest(description(qLive)).model == qLive.model && quote(qLive) == -1,
          "Live fields survive serialization");
    Jobs liveJobs;
    rejects([&] { liveJobs.approve(qLive, digest(qLive), 5000000); }, "unknown");
    check(amount(126000) == "$0.126" && amount(84000) == "$0.084" && amount(2000) == "$0.002" &&
              amount(3000) == "$0.003" && amount(3146) == "$0.003146" &&
              amount(1000001) == "$1.000001" && amount(0) == "Free" && amount(-1) == "Price unknown" &&
              amount(1000000) == "$1.00",
          "Preserve fractional cents and distinguish free from unquoted");
    for (Money unit : {1LL, 11700LL, 100000000000LL}) {
        const auto display = amount(unit);
        check(qRound64(display.mid(1).toDouble() * 1000000) == unit, "Price label round trip");
    }

    auto connection = account(Service::Fal);
    qLive.account = connection.name;
    qLive.binding = connection.binding();
    const auto liveId = liveJobs.approve(qLive, digest(qLive), -1);
    liveJobs.begin(liveId);
    Scripted live;
    live.replies = {json(200, {{"request_id", "new1"}}), json(200, {{"status", "COMPLETED"}}),
                    json(200, {{"videos", QJsonArray{"https://v3.fal.media/take.mp4"}}})};
    Remote custom(connection, dummy(), std::make_shared<std::atomic_bool>(true), live.wire());
    const auto receipt = custom.submit({{}, liveJobs.at(liveId)}, {});
    check(receipt.kind == Event::Queued &&
              live.received.front().url == QUrl("https://queue.fal.run/lab/new-model/t2v") &&
              live.body(0)["duration"] == 5 && live.body(0)["prompt"] == "Rain" &&
              live.body(0)["quality"] == "pro",
          "Submit an unbundled model with the selected inputs, preserving JSON types");
    liveJobs.acknowledge(liveId, receipt.remote);
    check(custom.inspect({{}, liveJobs.at(liveId)}, {}).kind == Event::Complete &&
              live.received.last().url.path() == "/lab/new-model/requests/new1",
          "Fal polls the owner and app and accepts a video list");
    auto changed = liveJobs.at(liveId);
    changed.request.model = "{}";
    rejects([&] { custom.inspect({{}, changed}, {}); }, "approval");
    const auto schema = falInputSchema(QJsonDocument::fromJson(R"({
        "paths":{"/model":{"post":{"requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/Input"}}}}}}},
        "components":{"schemas":{"Input":{"required":["prompt","image_urls"],"properties":{"prompt":{},"image_urls":{},"num_images":{}}}}}
    })")
                                           .object());
    const auto fields = falDefaults(schema, "image-to-image");
    check(fields["image_urls"] == "$images" && fields["num_images"] == 1 &&
              fields["prompt"] == "$prompt",
          "Resolve the endpoint input schema and prepare placeholders");
    qLive.model = QString::fromUtf8(QJsonDocument(fields).toJson());
    qLive.route = liveFalId("lab/edit", Task::Image, fields);
    check(route(qLive.route).minRefs == 1 &&
              falInput(qLive, {"https://v3.fal.media/guide.png"})["image_urls"].toArray().size() == 1,
          "Approved references fill image arrays");
    check(!falInputIssue({{"num_images", 3}}).isEmpty(), "Reject multiple images");
    auto w = input(connection, "fal.kling");
    auto key = dummy();
    auto gate = std::make_shared<std::atomic_bool>(false);
    Scripted http;
    Remote provider(connection, key, gate, http.wire());
    rejects([&] { provider.submit(w, {}); }, "offline");
    check(http.received.isEmpty(), "No traffic while offline");
    gate->store(true);
    auto stale = w;
    stale.job.request.seconds = 7;
    rejects([&] { provider.submit(stale, {}); }, "approval");
    check(http.received.isEmpty(), "Review before submit");
    http.replies = {json(200, {{"request_id", "q12"}}), json(200, {{"status", "IN_QUEUE"}}),
                    json(200, {{"status", "IN_PROGRESS"}}), json(200, {{"status", "COMPLETED"}}),
                    json(200, {{"video", QJsonObject{{"url", "https://v3b.fal.media/output.mp4"}}}})};
    auto start = provider.submit(w, {});
    check(start.remote == "q12" && start.kind == Event::Queued, "Queue receipt");
    check(http.received[0].url ==
                  QUrl("https://queue.fal.run/fal-ai/kling-video/v3/standard/text-to-video") &&
              http.received[0].authorization == "Key " + key && http.body(0)["duration"] == "5" &&
              http.body(0)["generate_audio"] == false && http.body(0)["prompt"] == w.job.request.prompt,
          "Kling uses a string duration and explicit audio");
    w.job.remote = start.remote;
    w.job.phase = Phase::Queued;
    check(provider.inspect(w, {}).kind == Event::Queued &&
              provider.inspect(w, {}).kind == Event::Running,
          "Fal queue progress");
    auto done = provider.inspect(w, {});
    check(done.kind == Event::Complete && done.url.host() == "v3b.fal.media", "Fal result obtained");
    check(http.received[1].url.path() == "/fal-ai/kling-video/requests/q12/status" &&
              http.received[4].url.path() == "/fal-ai/kling-video/requests/q12",
          "Request paths use the parent app");
    http.replies = {json(202, {{"status", "CANCELLATION_REQUESTED"}}), json(200, {{"status", "OK"}})};
    check(provider.cancel(w, {}).kind == Event::Running &&
              provider.cancel(w, {}).kind == Event::Cancelled && http.received.last().method == "PUT",
          "Fal asynchronous cancellation");
    http.replies = {json(200, {{"prices", QJsonArray{QJsonObject{{"unit_price", .084}}}}})};
    provider.checkAccount({});
    check(http.received.last().url.host() == "api.fal.ai" && http.received.last().method == "GET" &&
              http.received.last().authorization == "Key " + key,
          "Read-only fal pricing check");
    auto second = input(connection, "fal.kling");
    second.job.request.route = "fal.ltx";
    second.job.request.seconds = 8;
    bind(second);
    http.replies = {json(200, {{"request_id", "ltx1"}})};
    check(provider.submit(second, {}).remote == "ltx1" &&
              http.body(http.received.size() - 1)["duration"] == 8 &&
              http.body(http.received.size() - 1)["resolution"] == "1080p",
          "Multiple models per account");
    http.replies = {{0, {}, 0}, json(503, {}), json(200, {}), {429, {}, 12}};
    for (int n = 0; n < 3; ++n)
        check(provider.submit(second, {}).kind == Event::Uncertain, "Ambiguous POST is never replayed");
    Remote interrupted(connection, key, gate, [](const Packet&, const media::Work&) -> Reply {
        throw std::runtime_error("The response was lost during submission.");
    });
    check(interrupted.submit(second, {}).kind == Event::Uncertain,
          "A transport exception during the paid POST must never report safe failure");
    auto limited = provider.inspect(w, {});
    check(limited.kind == Event::Retry && limited.delay >= 12, "Respect Retry-After during polling");
    http.replies = {{422, R"({"detail":[{"loc":["body","duration"],"msg":"secret-test-prompt"}]})"}};
    auto invalid = provider.submit(second, {});
    check(invalid.kind == Event::Failed && invalid.message.contains("422") &&
              invalid.message.contains("duration") && !invalid.message.contains("secret-test-prompt"),
          "Name the rejected field and HTTP status without raw provider data");
    http.replies = {{404, {}}};
    const auto missing = provider.inspect(w, {});
    check(missing.kind == Event::Paused && missing.message.contains("404") &&
              missing.message.contains("history"),
          "Give a recovery path for unavailable receipts");
    rejects([&] { provider.submit(w, {}); }, "already");
    w.job.remote = "../wrong";
    rejects([&] { provider.inspect(w, {}); }, "receipt");
    check(quote(second.job.request) == 480000 && amount(480000) == "$0.48",
          "Route-specific cost estimate");
}
void higgsContract() {
    auto accountInfo = account(Service::Higgsfield);
    auto w = input(accountInfo, "higgs.pix");
    auto token = dummy();
    auto gate = std::make_shared<std::atomic_bool>(true);
    Scripted http;
    Remote adapter(accountInfo, token, gate, http.wire());
    http.replies = {json(202, {{"status", "queued"}, {"request_id", "abc-123"}}),
                    json(200, {{"status", "in_progress"}}),
                    json(200, {{"status", "completed"},
                               {"video", QJsonObject{{"url", "https://cdn.higgsfield.ai/shot.mp4"}}}})};
    auto queued = adapter.submit(w, {});
    check(queued.kind == Event::Queued && queued.remote == "abc-123", "Higgsfield queue receipt");
    const auto& sent = http.received.first();
    check(sent.url.toString() == "https://broker.example.org/v1/submit" && sent.method == "POST" &&
              sent.authorization == "Bearer " + token &&
              http.body(0)["endpoint"] == "pixverse/v6/text-to-video" &&
              http.body(0)["operation"] == w.job.id && http.body(0)["input"].toObject()["duration"] == 5,
          "Use scoped broker token and unique operation with numeric duration");
    w.job.phase = Phase::Queued;
    w.job.remote = queued.remote;
    check(adapter.inspect(w, {}).kind == Event::Running &&
              adapter.inspect(w, {}).kind == Event::Complete,
          "Result lives on Higgsfield status response");
    check(http.received[1].url.path() == "/v1/requests/abc-123/status", "Only poll the trusted broker");
    http.replies = {json(400, {}), json(202, {}), json(200, {{"status", "nsfw"}})};
    check(adapter.cancel(w, {}).kind == Event::Running &&
              adapter.cancel(w, {}).kind == Event::Cancelled && http.received.last().method == "POST",
          "Cancellation race handled");
    check(adapter.inspect(w, {}).kind == Event::Failed, "Moderated requests don't attach a take");
    auto wan = input(accountInfo, "higgs.wan");
    http.replies = {json(200, {{"request_id", "id-2"}})};
    check(adapter.submit(wan, {}).kind == Event::Queued &&
              http.body(http.received.size() - 1)["endpoint"] == "wan/v2.7/text-to-video",
          "Second broker route");
    auto swapped = accountInfo;
    swapped.host = QUrl("https://other.example.org");
    Remote changed(swapped, token, gate, http.wire());
    rejects([&] { changed.submit(wan, {}); }, "connection");
    for (auto address : {"http://example.org", "https://user@site.example",
                         "https://a.example/scope?secret=bad", "file:///tmp"}) {
        auto invalid = accountInfo;
        invalid.host = QUrl(address);
        rejects([&] { Remote bad(invalid, token, gate, http.wire()); }, "HTTPS");
    }
}
struct MotionCase {
    const char* id;
    Service service;
    const char* endpoint;
    const char* apiModel;
    int seconds;
    Money rate;
    Money withSound = -1;
    int pictures = 0;
};
QList<MotionCase> additionalModels() {
    const auto fal = Service::Fal, runway = Service::Runway, replicate = Service::Replicate,
               grok = Service::Grok;
    const auto text = "v1/text_to_video", start = "v1/image_to_video";
    const auto lite = "v1/models/bytedance/seedance-1-lite/predictions";
    const auto fast = "v1/models/bytedance/seedance-1-pro-fast/predictions";
    const auto pro = "v1/models/bytedance/seedance-1-pro/predictions";
    return {
        {"fal.kling-pro", fal, "fal-ai/kling-video/v3/pro/text-to-video", "", 5, 112000, 168000},
        {"fal.kling-pro-start", fal, "fal-ai/kling-video/v3/pro/image-to-video", "", 5, 112000, 168000,
         1},
        {"fal.ltx-start", fal, "fal-ai/ltx-2.3/image-to-video/fast", "", 8, 60000, 60000, 1},
        {"fal.wan", fal, "fal-ai/wan/v2.7/text-to-video", "", 5, 100000},
        {"fal.wan-start", fal, "fal-ai/wan/v2.7/image-to-video", "", 5, 100000, -1, 1},
        {"fal.kling4-reference", fal, "kling/v4/reference-to-video", "", 10, 235000, -1, 10},
        {"fal.wan-reference-hd", fal, "fal-ai/wan/v2.7/reference-to-video", "", 8, 100000, -1, 4},
        {"fal.wan-reference", fal, "fal-ai/wan/v2.7/reference-to-video", "", 5, 100000, -1, 4},
        {"fal.wan3", fal, "alibaba/wan-3.0/text-to-video", "", 5, 50000, 50000},
        {"fal.wan3-start", fal, "alibaba/wan-3.0/image-to-video", "", 5, 50000, 50000, 1},
        {"runway.turbo", runway, start, "gen4_turbo", 5, 50000, -1, 1},
        {"runway.veo", runway, text, "veo3.1", 6, 200000, 400000},
        {"runway.veo-start", runway, start, "veo3.1", 6, 200000, 400000, 1},
        {"runway.veo-fast", runway, text, "veo3.1_fast", 4, 100000, 150000},
        {"runway.veo-fast-start", runway, start, "veo3.1_fast", 4, 100000, 150000, 1},
        {"runway.h3", runway, text, "h3_max", 5, 50000},
        {"runway.h3-start", runway, start, "h3_max", 5, 50000, -1, 1},
        {"replicate.seedance-start", replicate, lite, "", 5, 36000, -1, 1},
        {"replicate.seedance-reference", replicate, lite, "", 5, 36000, -1, 4},
        {"replicate.fast", replicate, fast, "", 5, 25000},
        {"replicate.fast-start", replicate, fast, "", 5, 25000, -1, 1},
        {"replicate.pro", replicate, pro, "", 5, 150000},
        {"replicate.pro-start", replicate, pro, "", 5, 150000, -1, 1},
        {"grok.lite", grok, "v1/videos/generations", "grok-imagine-video-1.5-lite", 5, 30000, 30000},
        {"grok.imagine15", grok, "v1/videos/generations", "grok-imagine-video-1.5", 5, 140000, 140000},
    };
}
void checkMotionFields(const MotionCase& expected, const Request& q, const QJsonObject& body) {
    const auto id = q.route;
    const auto service = expected.service;
    const auto payload = service == Service::Replicate ? body["input"].toObject() : body;
    const auto promptField = service == Service::Runway ? "promptText" : "prompt";
    check(payload[promptField] == q.prompt, "Full creative direction and punctuation survive transport");
    for (const auto* key :
         {"style", "prompt_extend", "negative_prompt", "negativePrompt", "multi_prompt", "camera"})
        check(!payload.contains(key), "Do not invent extra style, camera, or negative instructions");
    const auto seconds = payload["duration"];
    if (id == "fal.kling4-reference")
        check(payload["resolution"] == "1080p" && payload["hdr"] == false &&
                  !payload.contains("generate_audio") && !payload.contains("start_image_url") &&
                  seconds == q.seconds && payload["aspect_ratio"] == "16:9",
              "Kling 4 uses a single SDR reference take");
    else if (id.startsWith("fal.kling"))
        check(seconds == QString::number(q.seconds), "Kling duration is a string");
    else
        check(seconds == q.seconds, "Numeric duration preserved");
    if (*expected.apiModel)
        check(payload["model"] == expected.apiModel, "Model identity is explicit on shared endpoints");
    if (expected.withSound >= 0) {
        const bool audio = service == Service::Runway || id.startsWith("fal.wan3");
        check(payload[audio ? "audio" : "generate_audio"] == q.nativeAudio,
              "Explicit native sound selection");
    }
    if (id.startsWith("runway.h3"))
        check(!payload.contains("ratio") && payload["resolution"] == "480p" &&
                  payload["promptExpansionMode"] == "disabled",
              "MiniMax disables prompt rewriting and uses the quoted tier");
    else if (service == Service::Runway)
        check(payload["ratio"] == "1280:720", "Runway HD aspect ratio");
    if (service == Service::Grok)
        check(payload["resolution"] == "720p" && payload["aspect_ratio"] == "16:9",
              "Grok quote matches the actual output tier");
    if (id.startsWith("fal.wan")) {
        check(payload["resolution"] == (id.startsWith("fal.wan3")      ? "480p"
                                        : id == "fal.wan-reference-hd" ? "1080p"
                                                                       : "720p") &&
                  payload["seed"] == q.seed,
              "WAN resolution and seed");
        if (id.startsWith("fal.wan-reference"))
            check(payload["multi_shots"] == false && !payload.contains("enable_prompt_expansion"),
                  "Reference model makes one continuous shot");
        else
            check(payload["enable_prompt_expansion"] == false, "WAN preserves the prompt verbatim");
    }
    if (service == Service::Replicate)
        check(payload["resolution"] == (id.startsWith("replicate.pro") ? "1080p" : "720p") &&
                  payload["camera_fixed"] == true && payload["seed"] == q.seed,
              "Seedance honors an explicit locked camera and the selected quality");
    if (!expected.pictures)
        return;
    if (service == Service::Fal) {
        if (expected.pictures > 1) {
            const auto urls =
                payload[id == "fal.kling4-reference" ? "image_urls" : "reference_image_urls"].toArray();
            check(urls.size() == expected.pictures, "Every requested reference is delivered");
            for (int i = 0; i < urls.size(); ++i)
                check(urls[i] == QString("https://v3.fal.media/guide-%1.png").arg(i), "Reference order");
        } else {
            const bool first = id.startsWith("fal.kling") || id.startsWith("fal.wan3");
            check(payload[first ? "start_image_url" : "image_url"] == "https://v3.fal.media/guide-0.png",
                  "The provider gets its documented image field");
        }
        return;
    }
    const auto images = expected.pictures > 1
                            ? payload["reference_images"].toArray()
                            : QJsonArray{payload[service == Service::Runway ? "promptImage" : "image"]};
    check(images.size() == expected.pictures, "Provider receives the full ordered set");
    for (int i = 0; i < images.size(); ++i) {
        const auto encoded = images.at(i).toString();
        const auto read = QImage::fromData(QByteArray::fromBase64(encoded.section(',', 1).toLatin1()));
        check(encoded.startsWith("data:image/png;base64,") && read.pixelColor(0, 0).red() == i + 1,
              "The exact approved image order survives inline transport");
    }
}
void modelSubmission(const MotionCase& expected, const QString& folder, const creative::References& refs,
                     bool sound) {
    Connection connection{expected.service, "Test", QUrl(videoService(expected.service)->origin),
                          creative::fresh()};
    const auto& model = route(expected.id);
    check(model.service == expected.service && model.task == Task::Motion &&
              model.endpoint == expected.endpoint && model.maxRefs == expected.pictures,
          "Bound route and reference capacity");
    auto gate = std::make_shared<std::atomic_bool>(true);
    Scripted script;
    Remote provider(connection, dummy(), gate, script.wire());
    Request q;
    q.account = connection.name;
    q.binding = connection.binding();
    q.title = "Lighthouse";
    q.route = model.id;
    q.seconds = expected.seconds;
    q.references = refs.mid(0, expected.pictures);
    q.seed = 1037;
    q.style = "Strike"; // A sample-film control left selected must never override a hosted shot.
    q.prompt = "Locked camera. No cut. Move LEFT across the road — then hold for 2 seconds.\nKeep “A7” "
               "visible.";
    check(quote(q) == q.seconds * expected.rate, "Silent rate matches exact model pricing");
    q.nativeAudio = sound;
    if (q.nativeAudio)
        check(quote(q) == q.seconds * expected.withSound, "Sound rate matches exact model pricing");
    Jobs jobs;
    rejects([&] { jobs.approve(q, digest(q), quote(q) - 1); }, "limit");
    const auto id = jobs.approve(q, digest(q), quote(q));
    jobs.begin(id);
    Workload work{folder, jobs.at(id)};
    if (expected.service == Service::Fal)
        for (int i = 0; i < expected.pictures; ++i) {
            script.replies << json(200,
                                   {{"upload_url", "https://v3.fal.media/upload"},
                                    {"file_url", QString("https://v3.fal.media/guide-%1.png").arg(i)}})
                           << json(200, {});
        }
    const auto key =
        expected.service == Service::Fal || expected.service == Service::Grok ? "request_id" : "id";
    script.replies << json(200, {{key, "made"}});
    const auto queued = provider.submit(work, {});
    check(queued.kind == Event::Queued && queued.remote == "made" && script.replies.isEmpty(),
          "All uploads complete and exactly one submit is accepted");
    const auto& packet = script.received.last();
    check(packet.url == connection.host.resolved(QUrl("/" + model.endpoint)) && packet.method == "POST",
          "Exact route and saved account origin");
    const auto payload = script.body(int(script.received.size() - 1));
    checkMotionFields(expected, q, payload);
    if (expected.service == Service::Fal) {
        for (int i = 0; i < expected.pictures; ++i)
            check(script.received[2 * i + 1].method == "PUT" &&
                      script.received[2 * i + 1].authorization.isEmpty(),
                  "No credentials on any signed upload");
        work.job.remote = queued.remote;
        work.job.phase = Phase::Queued;
        script.replies << json(200, {{"status", "COMPLETED"}})
                       << json(200,
                               {{"video", QJsonObject{{"url", "https://v3.fal.media/result.mp4"}}}});
        check(provider.inspect(work, {}).kind == Event::Complete &&
                  script.received.last().url.path() ==
                      "/" + model.endpoint.section('/', 0, 1) + "/requests/made",
              "The model uses its own parent app path to retrieve the video");
    }
}
void oversizedFrame(const QTemporaryDir& temp) {
    const Connection saved{Service::Replicate, "Studio", QUrl(videoService(Service::Replicate)->origin),
                           creative::fresh()};
    auto dynamic = input(saved, "replicate.fast", temp.path());
    dynamic.job.request.route = "replicate.fast-start";
    dynamic.job.request.prompt = "Follow them on a moving camera. No fixed camera. Hold the last frame.";
    QImage picture(1024, 1024, QImage::Format_RGB32);
    QRandomGenerator random(8067);
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, random.generate() | 0xff000000);
    const auto original = creative::storeReference(temp.path(), picture);
    dynamic.job.request.references.append({creative::fresh(), creative::fresh(), "Front", original});
    bind(dynamic);
    auto gate = std::make_shared<std::atomic_bool>(true);
    Scripted script;
    script.replies << json(201, {{"id", "moving"}});
    Remote api(saved, dummy(), gate, script.wire());
    check(api.submit(dynamic, {}).kind == Event::Queued, "Submit a large camera reference");
    const auto packet = script.body(0)["input"].toObject();
    const auto uri = packet["image"].toString();
    check(!packet["camera_fixed"].toBool() && packet["prompt"] == dynamic.job.request.prompt,
          "A negative constraint must not enable a fixed camera");
    check(uri.size() <= 256000 && uri.startsWith("data:image/jpeg;base64,") &&
              !QImage::fromData(QByteArray::fromBase64(uri.section(',', 1).toLatin1())).isNull() &&
              creative::loadPicture(creative::referencePath(temp.path(), original)) ==
                  picture.convertToFormat(QImage::Format_ARGB32),
          "Bound the inline derivative while leaving the approved reference intact");
    dynamic.job.request.prompt = "Locked camera. Then the camera pans right and zooms in.";
    bind(dynamic);
    script.replies << json(201, {{"id", "second"}});
    check(api.submit(dynamic, {}).kind == Event::Queued &&
              !script.body(1)["input"].toObject().contains("camera_fixed"),
          "A deliberate move later in the shot cannot be overridden by a global camera lock");
    dynamic.job.request.prompt = "Locked camera. No pan. No zoom. Crossing a railroad track.";
    bind(dynamic);
    script.replies << json(201, {{"id", "fixed"}});
    check(api.submit(dynamic, {}).kind == Event::Queued &&
              script.body(2)["input"].toObject()["camera_fixed"] == true,
          "A movement exclusion or a railroad track never cancels a fixed shot");
}
void allVideoDirections(const QString& folder, const QString& digestOfFrame) {
    creative::Book book;
    auto id = book.addAsset("Character", "River Song", "Wide shot. Standing still. Show every angle.");
    book.approve(book.offer(id, "Front", digestOfFrame, "Test"));
    const QString direction = "Locked camera. River Song walks LEFT. No cut. Keep the green hat.";
    const auto text = book.saveShot({}, "Storm", direction, 5);
    const auto visual = book.saveShot(
        {}, "Storm", "Locked camera. @RiverSong.front walks LEFT. No cut. Keep the green hat.", 5);
    QSet<QString> seen;
    for (const auto& model : catalog()) {
        if (model.task != Task::Motion || !model.api())
            continue;
        check(!seen.contains(model.id), "Each hosted model ID is unique");
        seen.insert(model.id);
        const auto& service = *videoService(model.service);
        Connection owner{model.service, "Test",
                         service.origin.isEmpty() ? QUrl("https://broker.example.org")
                                                  : QUrl(service.origin),
                         creative::fresh()};
        auto request = motion(book.shot(model.minRefs ? visual : text), model.id, 7);
        request.account = owner.name;
        request.binding = owner.binding();
        request.seconds = model.minSeconds;
        request.style = "Strike";
        request.prompt = expand(request.prompt, book, request.references, model);
        Jobs tasks;
        const auto operation = tasks.approve(request, digest(request), -1);
        tasks.begin(operation);
        Scripted wire;
        if (model.service == Service::Fal && model.minRefs)
            wire.replies << json(200, {{"upload_url", "https://v3.fal.media/upload"},
                                       {"file_url", "https://v3.fal.media/start.png"}})
                         << json(200, {});
        wire.replies << json(200, {{"id", "test1"}, {"request_id", "test1"}});
        Remote provider(owner, dummy(), std::make_shared<std::atomic_bool>(true), wire.wire());
        check(provider.submit({folder, tasks.at(operation)}, {}).kind == Event::Queued &&
                  wire.replies.empty(),
              "One submission reaches the requested service");
        auto payload = wire.body(int(wire.received.size() - 1));
        if (payload.contains("input"))
            payload = payload["input"].toObject();
        const auto field = model.service == Service::Runway ? "promptText" : "prompt";
        const auto sentPrompt = payload[field].toString();
        if (model.id == "fal.kling4-reference") {
            check(sentPrompt.startsWith(direction + "\n") &&
                      sentPrompt.contains("@Image1: Character reference for River Song") &&
                      !sentPrompt.contains("@RiverSong") && !payload.contains("start_image_url"),
                  "Kling 4 binds approved image slots without making the character an opening still");
        } else if (model.referenceMode == ReferenceMode::References) {
            check(sentPrompt.startsWith(direction + "\n") &&
                      sentPrompt.contains("Image 1: Character reference for River Song") &&
                      sentPrompt.contains("ignore reference backdrop") && !sentPrompt.contains('@') &&
                      !sentPrompt.contains("Profile") && !sentPrompt.contains("Turnaround") &&
                      !payload.contains("style") && !payload.contains("camera"),
                  "Reference route binds identity and backdrop key cleanly for " +
                      model.id.toStdString());
        } else {
            check(sentPrompt == direction && !payload.contains("style") && !payload.contains("camera"),
                  "No demo, competing shot angle, extra subject or truncation for " +
                      model.id.toStdString());
        }
    }
    check(seen.size() >= 39, "All supported hosted video paths were exercised");
}
QJsonObject submitAspect(const QString& routeId, const QString& ratio, const QString& folder,
                        const creative::References& refs) {
    const auto& model = route(routeId);
    const auto& service = *videoService(model.service);
    Connection connection{model.service, "Test",
                          service.origin.isEmpty() ? QUrl("https://broker.example.org")
                                                   : QUrl(service.origin),
                          creative::fresh()};
    Request q;
    q.route = model.id;
    q.title = "Aspect";
    q.prompt = "Lantern glows in rain.";
    q.seconds = model.minSeconds;
    q.account = connection.name;
    q.binding = connection.binding();
    q.aspectRatio = ratio;
    q.references = refs.mid(0, model.minRefs);
    Jobs jobs;
    const auto id = jobs.approve(q, digest(q), -1);
    jobs.begin(id);
    Scripted script;
    if (model.service == Service::Fal)
        for (int i = 0; i < q.references.size(); ++i)
            script.replies << json(200, {{"upload_url", "https://v3.fal.media/upload"},
                                         {"file_url", QString("https://v3.fal.media/ref-%1.png").arg(i)}})
                           << json(200, {});
    script.replies << json(200, {{"id", "aspect1"}, {"request_id", "aspect1"}});
    Remote provider(connection, dummy(), std::make_shared<std::atomic_bool>(true), script.wire());
    check(provider.submit({folder, jobs.at(id)}, {}).kind == Event::Queued && script.replies.isEmpty(),
          "Aspect ratio submission succeeds for " + routeId.toStdString() + " " + ratio.toStdString());
    auto payload = script.body(int(script.received.size() - 1));
    if (payload.contains("input"))
        payload = payload["input"].toObject();
    return payload;
}
void aspectRatioPayloads(const QString& folder, const creative::References& refs) {
    const QStringList all{"16:9", "9:16", "1:1", "4:3", "21:9"};
    const QStringList wan{"16:9", "9:16", "1:1", "4:3"};
    const QStringList kling{"16:9", "9:16", "1:1"};
    const QStringList dual{"16:9", "9:16"};

    for (const auto& ratio : all) {
        check(submitAspect("runway.gen45", ratio, folder, refs)["ratio"] ==
                  creative::aspectSpec(ratio).runwayRatio,
              "Runway maps ratio for " + ratio.toStdString());
        check(submitAspect("replicate.seedance", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("replicate.seedance-reference", ratio, folder, refs)["aspect_ratio"] ==
                      ratio,
              "Replicate T2V and reference routes forward aspect_ratio for " + ratio.toStdString());
        check(submitAspect("luma.ray", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("higgs.pix", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("higgs.wan", ratio, folder, refs)["aspect_ratio"] == ratio,
              "Luma and Higgsfield T2V forward aspect_ratio for " + ratio.toStdString());
    }
    for (const auto& ratio : wan) {
        check(submitAspect("fal.wan-reference", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("fal.wan", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("fal.wan3", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("grok.imagine", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("higgs.reference", ratio, folder, refs)["aspect_ratio"] == ratio,
              "Wan, Grok, and Higgsfield reference forward aspect_ratio for " + ratio.toStdString());
    }
    for (const auto& ratio : kling) {
        check(submitAspect("fal.animate", ratio, folder, refs)["aspect_ratio"] == ratio &&
                  submitAspect("fal.kling-pro-start", ratio, folder, refs)["aspect_ratio"] == ratio,
              "Kling I2V forwards aspect_ratio for " + ratio.toStdString());
    }
    for (const auto& ratio : dual) {
        check(submitAspect("fal.ltx-start", ratio, folder, refs)["aspect_ratio"] == ratio,
              "LTX I2V forwards aspect_ratio for " + ratio.toStdString());
        check(submitAspect("wavespeed.wan", ratio, folder, refs)["size"] ==
                  creative::aspectSpec(ratio).waveSpeed,
              "WaveSpeed maps size for " + ratio.toStdString());
    }

    const auto muse = submitAspect("fal.muse2-start", "4:3", folder, refs);
    check(muse["duration"] == 4 && muse["resolution"] == "720p" && muse["aspect_ratio"] == "4:3" &&
              muse.contains("image_url") && !muse.contains("generate_audio"),
          "Muse uses integer seconds and native sound");
    const auto kling4 = submitAspect("fal.kling4-start", "16:9", folder, refs);
    check(kling4.contains("start_image_url") && !kling4.contains("aspect_ratio") &&
              kling4["duration"] == 3 && kling4["hdr"] == false &&
              submitAspect("fal.kling4", "21:9", folder, refs)["aspect_ratio"] == "21:9",
          "Kling 4 start and text use distinct framing controls");
    const auto veo = submitAspect("fal.veo-lite-start", "9:16", folder, refs);
    check(veo["duration"] == "4s" && veo["resolution"] == "720p" && veo["generate_audio"] == false &&
              veo.contains("image_url") && veo["aspect_ratio"] == "9:16",
          "Veo pins duration units and sound");
    Request clip;
    clip.route = "fal.veo-lite";
    clip.seconds = 6;
    check(quote(clip) == 180000, "Veo Lite silent cost");
    clip.nativeAudio = true;
    check(quote(clip) == 300000, "Veo Lite sound cost");
    for (const auto& r : catalog()) {
        if (r.task != Task::Image || r.service != Service::Fal)
            continue;
        const auto image = submitAspect(r.id, "21:9", folder, refs);
        check(image["output_format"] == "png" && !image.contains("duration"),
              "Image request stays a still");
        if (r.id.startsWith("fal.nano"))
            check(image["aspect_ratio"] == "21:9" && image["limit_generations"] == true &&
                      image["num_images"] == 1 && (r.id == "fal.nano" || image["resolution"] == "1K"),
                  "Nano Banana limits output to one still");
        else
            check(image["image_size"].isObject(), "FLUX preserves wide framing");
    }
    for (const auto& ratio : all) {
        const auto size = submitAspect("fal.flux2-max", ratio, folder, refs)["image_size"].toObject();
        const auto pixels = size["width"].toInt() * size["height"].toInt();
        check(pixels > 0 && pixels <= 1000000, "FLUX.2 Max stays inside the first megapixel rate");
    }
    // fal.flux image_size mapping (including empty default -> square_hd and 21:9 custom object)
    check(submitAspect("fal.flux", "", folder, refs)["image_size"] == "square_hd" &&
              submitAspect("fal.flux", "1:1", folder, refs)["image_size"] == "square_hd" &&
              submitAspect("fal.flux", "16:9", folder, refs)["image_size"] == "landscape_16_9" &&
              submitAspect("fal.flux", "9:16", folder, refs)["image_size"] == "portrait_16_9" &&
              submitAspect("fal.flux", "4:3", folder, refs)["image_size"] == "landscape_4_3" &&
              submitAspect("fal.flux", "21:9", folder, refs)["image_size"].toObject() ==
                  QJsonObject{{"width", 1344}, {"height", 576}},
          "fal.flux maps every aspect ratio cleanly");

    // Routes whose upstream API derives framing from input image or fixed draft output must omit ratio
    for (const auto* omitted : {"higgs.animate", "fal.wan-start", "fal.wan3-start",
                                "replicate.seedance-start", "replicate.fast-start",
                                "replicate.pro-start", "runway.h3", "runway.h3-start"}) {
        const auto payload = submitAspect(omitted, "16:9", folder, refs);
        check(!payload.contains("aspect_ratio") && !payload.contains("ratio"),
              QString(omitted).toStdString() + " omits aspect ratio");
    }
}
void newMotionModels() {
    QTemporaryDir temp;
    check(temp.isValid(), "Isolated model contract inputs");
    creative::References refs;
    for (int i = 0; i < 10; ++i) {
        QImage image(512, 512, QImage::Format_RGB32);
        image.fill(QColor(i + 1, 80, 120));
        refs.append({creative::fresh(), creative::fresh(), "Front",
                     creative::storeReference(temp.path(), image)});
    }
    for (const auto& expected : additionalModels()) {
        modelSubmission(expected, temp.path(), refs, false);
        if (expected.withSound >= 0)
            modelSubmission(expected, temp.path(), refs, true);
    }
    allVideoDirections(temp.path(), refs.first().digest);
    aspectRatioPayloads(temp.path(), refs);
    oversizedFrame(temp);
}
void videoAccounts() {
    newMotionModels();
    QTemporaryDir tmp;
    QSettings prefs(tmp.filePath("connections.ini"), QSettings::IniFormat);
    struct Case {
        QString id, routeName, host, submit, poll, body, progress, result, file;
        Money fiveSeconds;
    };
    const QList<Case> cases = {
        {"runway", "runway.gen45", "api.dev.runwayml.com", "/v1/text_to_video", "/v1/tasks/abc",
         R"({"model":"gen4.5","promptText":"Distant storm","ratio":"1280:720","duration":5})",
         R"({"id":"abc","status":"THROTTLED"})",
         R"({"id":"abc","status":"SUCCEEDED","output":["https://cdn.cloudfront.net/a.mp4"]})",
         "cdn.cloudfront.net", 600000},
        {"replicate", "replicate.seedance", "api.replicate.com",
         "/v1/models/bytedance/seedance-1-lite/predictions", "/v1/predictions/abc",
         R"({"input":{"prompt":"Distant storm","resolution":"720p","aspect_ratio":"16:9","duration":5}})",
         R"({"id":"abc","status":"starting"})",
         R"({"id":"abc","status":"succeeded","output":"https://replicate.delivery/a.mp4"})",
         "replicate.delivery", 180000},
        {"luma", "luma.ray", "api.lumalabs.ai", "/dream-machine/v1/generations/video",
         "/dream-machine/v1/generations/abc",
         R"({"model":"ray-2","prompt":"Distant storm","resolution":"720p","duration":"5s","aspect_ratio":"16:9"})",
         R"({"id":"abc","state":"queued"})",
         R"({"id":"abc","state":"completed","assets":{"video":"https://storage.cdn-luma.com/a.mp4"}})",
         "storage.cdn-luma.com", -1},
        {"grok", "grok.imagine", "api.grok.com", "/v1/videos/generations", "/v1/videos/abc",
         R"({"model":"grok-imagine-video","prompt":"Distant storm","resolution":"720p","duration":5,"aspect_ratio":"16:9"})",
         R"({"status":"pending"})",
         R"({"status":"done","video":{"url":"https://vidgen.x.ai/a.mp4","respect_moderation":true}})",
         "vidgen.x.ai", 350000},
        {"wavespeed", "wavespeed.wan", "api.wavespeed.ai", "/api/v3/wavespeed-ai/wan-2.2/t2v-720p",
         "/api/v3/predictions/abc/result",
         R"({"prompt":"Distant storm","size":"1280*720","duration":5})",
         R"({"data":{"id":"abc","status":"created"}})",
         R"({"data":{"id":"abc","status":"completed","outputs":["https://cdn.wavespeed.ai/a.mp4"]}})",
         "cdn.wavespeed.ai", 300000}};
    for (const auto& c : cases) {
        Connections store(prefs);
        auto item = store.prepare(c.id, "Studio", "https://untrusted.example");
        check(item.host == QUrl("https://" + c.host), "A provider key always goes to its official API");
        store.remember(item);
        Connections reopened(prefs);
        const auto saved = reopened.get(item.service);
        check(saved.binding() == item.binding() && reopened.list().last().toMap()["provider"] == c.id,
              "Account remembered with the right service");
        auto w = input(saved, c.routeName);
        check(w.job.online() && w.job.estimate == c.fiveSeconds, "Explicit video pricing");
        auto gate = std::make_shared<std::atomic_bool>(true);
        auto secret = dummy();
        Scripted http;
        auto tampered = saved;
        tampered.host = QUrl("https://untrusted.example");
        rejects([&] { Remote invalid(tampered, secret, gate, http.wire()); }, "HTTPS");
        Remote api(saved, secret, gate, http.wire());
        http.replies = {{503, {}},
                        {201, c.id == "grok"        ? R"({"request_id":"abc"})"
                              : c.id == "wavespeed" ? R"({"data":{"id":"abc"}})"
                                                    : R"({"id":"abc"})"},
                        {200, c.progress.toUtf8()},
                        {200, c.result.toUtf8()}};
        check(api.submit(w, {}).kind == Event::Uncertain && http.received.size() == 1,
              "No replay when the submit response is lost");
        const auto created = api.submit(w, {});
        check(created.kind == Event::Queued && created.remote == "abc" &&
                  http.received.first().url == saved.host.resolved(QUrl(c.submit)) &&
                  http.received.first().method == "POST" &&
                  http.received.first().authorization == "Bearer " + secret &&
                  http.body(0) == QJsonDocument::fromJson(c.body.toUtf8()).object(),
              "Provider-specific request and receipt for " + c.id.toStdString());
        w.job.phase = Phase::Queued;
        w.job.remote = "abc";
        check(api.inspect(w, {}).kind == Event::Queued &&
                  http.received.last().url == saved.host.resolved(QUrl(c.poll)) &&
                  http.received.last().method == "GET",
              "Inspect the original receipt");
        const auto result = api.inspect(w, {});
        check(result.kind == Event::Complete && result.url.host() == c.file,
              "Result URL for " + c.id.toStdString());
        auto hostile = c.result;
        hostile.replace(c.file, c.file + ".example.org");
        auto mismatched = c.result;
        mismatched.replace("\"abc\"", "\"wrong\"");
        if (c.id == "grok")
            mismatched.insert(1, R"("request_id":"wrong",)");
        http.replies = {{200, hostile.toUtf8()}, {200, mismatched.toUtf8()}, {429, {}, 33}};
        check(api.inspect(w, {}).kind == Event::Paused && api.inspect(w, {}).kind == Event::Paused &&
                  api.inspect(w, {}).delay == 33,
              "Unsafe media, receipt mismatches and throttling");
        auto invalid = w.job.request;
        invalid.seconds = 7;
        if (c.id == "luma" || c.id == "replicate" || c.id == "wavespeed")
            check(!explain(invalid).isEmpty(), "Discrete durations are enforced");
        if (c.id == "runway") {
            invalid.prompt = QString(1001, 'A');
            check(!explain(invalid).isEmpty(), "Runway prompt length");
        }
        if (c.id == "replicate") {
            http.replies = {{200, R"({"id":"abc","status":"canceled"})"}};
            check(api.cancel(w, {}).kind == Event::Cancelled &&
                      http.received.last().url.path() == "/v1/predictions/abc/cancel" &&
                      http.received.last().method == "POST",
                  "Replicate confirms cancellation");
        } else {
            const auto before = http.received.size();
            rejects([&] { api.cancel(w, {}); }, "cancellation");
            check(http.received.size() == before, "Never issue an unsupported cancellation");
        }
        if (c.id == "grok") {
            auto declined = c.result;
            declined.replace("true", "false");
            http.replies = {{200, declined.toUtf8()}};
            check(api.inspect(w, {}).kind == Event::Failed, "Moderation prevents a Grok download");
        }
        if (c.id == "luma") {
            auto flash = input(saved, "luma.flash");
            flash.job.request.seconds = 9;
            bind(flash);
            http.replies = {json(201, {{"id", "flash"}})};
            check(api.submit(flash, {}).remote == "flash" &&
                      http.body(http.received.size() - 1)["model"] == "ray-flash-2" &&
                      http.body(http.received.size() - 1)["duration"] == "9s",
                  "Luma Flash mapping");
        }
        if (c.id == "runway") {
            check(http.received.first().runwayVersion == "2024-11-06" &&
                      http.received.last().runwayVersion == "2024-11-06",
                  "Runway requires the version header on submit and status");
            auto animate = input(saved, "runway.gen45", tmp.path());
            auto ref = creative::storeReference(tmp.path(), creative::study("Prop", "Main", "Lamp", 1));
            animate.job.request.route = "runway.animate";
            animate.job.request.references.append({creative::fresh(), creative::fresh(), "Main", ref});
            bind(animate);
            http.replies = {json(201, {{"id", "animate"}})};
            check(api.submit(animate, {}).remote == "animate" &&
                      http.received.last().url.path() == "/v1/image_to_video" &&
                      http.body(http.received.size() - 1)["promptImage"].toString().startsWith(
                          "data:image/png;base64,iVBOR"),
                  "Only the approved image goes to Runway");
        }
        http.replies = {
            {401, {}},
            {200, "{}"},
            {200,
             R"({"api_key_blocked":false,"creditBalance":3,"credit_balance":3,"username":"test","data":{"balance":5}})"}};
        rejects([&] { api.checkAccount({}); }, "denied");
        rejects([&] { api.checkAccount({}); }, "confirm");
        api.checkAccount({});
        check(http.received.last().method == "GET" && http.received.last().url.host() == c.host &&
                  http.received.last().body.isEmpty(),
              "Key checks carry no project material");
        reopened.forget(saved.service, saved.name);
        check(!Connections(prefs).connected(saved.service), "Disconnect survives restart");
    }
    rejects([&] { Connections(prefs).prepare("unknown", "Studio", {}); }, "supported");
}
void handling(const QString& folder, const QString& fixture) {
    auto project = Project::create(folder + "/Contract.aureon", "Contract");
    auto connection = account(Service::Fal);
    Scripted http;
    auto gate = std::make_shared<std::atomic_bool>(true);
    Remote api(connection, dummy(), gate, http.wire());
    auto q = input(connection, "fal.kling", project->folder());
    auto digest =
        creative::storeReference(project->folder(), creative::study("Prop", "Main", "Wood", 1));
    auto& request = q.job.request;
    request.route = "fal.animate";
    request.references.append({creative::fresh(), creative::fresh(), "Main", digest});
    bind(q);
    http.replies = {json(200, {{"upload_url", "https://v3.fal.media/upload"},
                               {"file_url", "https://v3.fal.media/approved.png"}}),
                    json(200, {}), json(200, {{"request_id", "new-id"}})};
    check(api.submit(q, {}).remote == "new-id" && http.received.size() == 3,
          "Approved reference upload");
    check(http.received[1].authorization.isEmpty() && http.received[1].method == "PUT" &&
              http.received[1].body.startsWith("\x89PNG"),
          "No authorization header on storage PUT");
    check(http.body(2)["start_image_url"] == "https://v3.fal.media/approved.png", "Approved URL mapped");
    auto excess = q;
    excess.job.request.references += request.references;
    bind(excess);
    rejects([&] { api.submit(excess, {}); }, "images");
    check(http.received.size() == 3, "Reject incompatible references before upload");
    for (auto untrusted : {"http://fal.media/", "https://127.0.0.1/m", "file:///tmp/x",
                           "https://fal.media.example.org/a", "https://api.fal.media:444/a"}) {
        rejects([&] { api.download(q, QUrl(untrusted), media::Engine(folder + "/cache"), {}); },
                "download");
    }
    QFile in(fixture);
    check(in.open(QIODevice::ReadOnly), "Fixture");
    http.replies = {{200, in.readAll(), 0}};
    q.job.phase = Phase::Downloading;
    q.job.remote = "new-id";
    auto result = api.download(q, QUrl("https://v3.fal.media/clip.mp4?expires=soon"),
                               media::Engine(folder + "/cache"), {});
    check(result.take && !result.take->sample && result.take->frames == 240 &&
              http.received.last().authorization.isEmpty(),
          "Staged downloaded output verified before attaching");
    http.replies = {{200, "invalid", 0}};
    rejects(
        [&] {
            api.download(q, QUrl("https://v3.fal.media/bad.mp4"), media::Engine(folder + "/cache"), {});
        },
        "read");
    check(!QFileInfo::exists(project->folder() + "/Takes/bad.mp4"),
          "Malformed download stays out of Takes");

    // Muse Video 2 Continue Video route contract, quote, explain, Jobs::open, and Remote::submit.
    const auto& cont = route("fal.muse2-continue");
    check(cont.endpoint == "meta/muse-video-2/continue-video" &&
              cont.referenceMode == ReferenceMode::VideoContinue && cont.minSeconds == 4 &&
              cont.maxSeconds == 30 && cont.unitCost == 80000,
          "fal.muse2-continue route metadata matches fal API");

    const QByteArray mp4Bytes("fake-mp4-video-payload");
    const QString vidDigest =
        QString::fromLatin1(QCryptographicHash::hash(mp4Bytes, QCryptographicHash::Sha256).toHex());
    QDir().mkpath(project->folder() + "/Assets");
    QFile stagedVid(project->folder() + "/Assets/" + vidDigest + ".mp4");
    check(stagedVid.open(QIODevice::WriteOnly) && stagedVid.write(mp4Bytes) == mp4Bytes.size(),
          "Stage continuation MP4 fixture");
    stagedVid.close();

    Request cReq;
    cReq.route = "fal.muse2-continue";
    cReq.prompt = "Camera slowly pulls back.";
    cReq.seconds = 5;
    cReq.account = connection.name;
    cReq.binding = connection.binding();
    cReq.model = QString::fromUtf8(
        QJsonDocument(QJsonObject{{"video", "bad"}, {"inputSeconds", 5}}).toJson(QJsonDocument::Compact));
    check(!explain(cReq).isEmpty(), "Reject invalid video digest for continue-video");
    cReq.model = QString::fromUtf8(
        QJsonDocument(QJsonObject{{"video", vidDigest}, {"inputSeconds", 3}}).toJson(QJsonDocument::Compact));
    check(!explain(cReq).isEmpty(), "Reject input video shorter than 4 seconds for continue-video");
    cReq.model = QString::fromUtf8(
        QJsonDocument(QJsonObject{{"video", vidDigest}, {"inputSeconds", 5}}).toJson(QJsonDocument::Compact));
    cReq.seconds = 3;
    check(!explain(cReq).isEmpty(), "Reject output duration shorter than 4 seconds for continue-video");
    cReq.seconds = 5;
    check(explain(cReq).isEmpty() && quote(cReq) == 800000,
          "Continue-video accepts valid digest/durations and quotes input+output seconds ($0.80)");

    Jobs cJobs;
    const auto cJobId = cJobs.approve(cReq, providers::digest(cReq), -1);
    cJobs.store(*project);
    const auto cReloaded = Jobs::open(*project);
    check(cReloaded.at(cJobId).available, "Persisted fal.muse2-continue job reloads as available");
    cJobs.begin(cJobId);
    Scripted cWire;
    cWire.replies << json(200, {{"upload_url", "https://v3.fal.media/upload_v"},
                                {"file_url", "https://v3.fal.media/clip.mp4"}})
                  << json(200, {})
                  << json(200, {{"request_id", "cont-req-1"}});
    Remote cRemote(connection, dummy(), std::make_shared<std::atomic_bool>(true), cWire.wire());
    const auto cSub = cRemote.submit({project->folder(), cJobs.at(cJobId)}, {});
    check(cSub.kind == Event::Queued && cWire.received.size() == 3,
          "Continue-video uploads MP4 and submits queued job");
    const auto initBody = QJsonDocument::fromJson(cWire.received.at(0).body).object();
    const auto postBody = QJsonDocument::fromJson(cWire.received.at(2).body).object();
    check(initBody["content_type"] == "video/mp4" &&
              cWire.received.at(1).mime == "video/mp4" &&
              cWire.received.at(2).url.path() == "/meta/muse-video-2/continue-video" &&
              postBody["video_url"] == "https://v3.fal.media/clip.mp4" &&
              postBody["duration"] == 5 && postBody["resolution"] == "720p" &&
              postBody["aspect_ratio"] == "16:9" && !postBody.contains("image_url") &&
              !postBody.contains("generate_audio"),
          "Continue-video sends exact fal video_url payload without image_url or generate_audio");
}
// Changing a finished shot: the shot goes out as a video and one edited video comes back.
void editingContract(const QString& folder) {
    auto project = Project::create(folder + "/edits.aureon", "Edits");
    const Connection connection{Service::Fal, "Edits", QUrl("https://queue.fal.run"), {}};
    const QByteArray movie("a few seconds of a shot");
    const QString shot =
        QCryptographicHash::hash(movie, QCryptographicHash::Sha256).toHex();
    QDir().mkpath(project->folder() + "/Assets");
    QFile staged(project->folder() + "/Assets/" + shot + ".mp4");
    check(staged.open(QIODevice::WriteOnly) && staged.write(movie) == movie.size(), "Stage a shot");
    staged.close();
    const auto submitted = [&](const Request& request) {
        auto jobs = Jobs::open(*project, false);
        const auto id = jobs.approve(request, providers::digest(request), -1);
        jobs.store(*project);
        check(Jobs::open(*project).at(id).available, "A saved edit can be resumed later");
        jobs.begin(id);
        Scripted wire;
        if (!request.references.isEmpty() || request.model.contains("video"))
            wire.replies << json(200, {{"upload_url", "https://v3.fal.media/upload"},
                                       {"file_url", "https://v3.fal.media/input"}})
                         << json(200, {});
        wire.replies << json(200, {{"request_id", "edit-1"}});
        Remote remote(connection, dummy(), std::make_shared<std::atomic_bool>(true), wire.wire());
        check(remote.submit({project->folder(), jobs.at(id)}, {}).kind == Event::Queued,
              "The edit is accepted");
        check(wire.received.last().url.path() == "/" + route(request.route).endpoint, "Edit endpoint");
        return QJsonDocument::fromJson(wire.received.last().body).object();
    };
    Request edit;
    edit.prompt = "Keep the fox walking forward in one smooth motion.";
    edit.account = connection.name;
    edit.binding = connection.binding();
    edit.seconds = 4;
    edit.route = "fal.kling4-edit";
    check(!explain(edit).isEmpty(), "An edit needs its shot");
    edit.model = QJsonDocument(QJsonObject{{"video", shot}}).toJson(QJsonDocument::Compact);
    // $0.094 a second at 720p, billed for the shot sent and the shot returned.
    check(explain(edit).isEmpty() && quote(edit) == 752000, "Quote both directions of an edit");
    check(submitted(edit) == QJsonObject{{"prompt", edit.prompt},
                                         {"video_url", "https://v3.fal.media/input"},
                                         {"resolution", "720p"},
                                         {"keep_audio", false},
                                         {"hdr", false}},
          "Kling edit payload");
    edit.route = "fal.kling4-edit-hd";
    check(quote(edit) == 1128000 && submitted(edit)["resolution"] == "1080p", "Kling edit in 1080p");
    edit.route = "fal.grok-edit";
    check(quote(edit) == 320000 && submitted(edit) == QJsonObject{{"prompt", edit.prompt},
                                                                  {"video_url",
                                                                   "https://v3.fal.media/input"},
                                                                  {"resolution", "720p"}},
          "Grok edit payload");
    edit.seconds = 9;
    check(explain(edit).contains("8 seconds"), "Grok returns at most eight seconds");
    for (const auto& model : editCatalog())
        check(model.referenceMode == ReferenceMode::VideoEdit && offered(model.id) &&
                  std::ranges::find(catalog(), model.id, &Route::id) == catalog().end(),
              "Editing models never appear among the models that make new shots");

    // A thumbnail can start from a frame of the film.
    QImage frame(1280, 720, QImage::Format_RGB32);
    frame.fill(Qt::darkCyan);
    Request cover;
    cover.view = coverView;
    cover.prompt = "A fox in the snow, bold and simple.";
    cover.account = connection.name;
    cover.binding = connection.binding();
    cover.references = {{{}, {}, "Frame", creative::storeReference(project->folder(), frame)}};
    check(cover.cover() && cover.picture(), "A thumbnail is a picture with no asset");
    cover.route = "fal.nano";
    check(!explain(cover).isEmpty(), "A text-only model cannot use the frame");
    cover.route = "fal.nano-edit";
    check(quote(cover) == 39800 &&
              submitted(cover) ==
                  QJsonObject{{"prompt", cover.prompt},
                              {"image_urls", QJsonArray{"https://v3.fal.media/input"}},
                              {"aspect_ratio", "16:9"},
                              {"num_images", 1},
                              {"limit_generations", true},
                              {"output_format", "png"}},
          "Nano Banana edit payload");
    cover.route = "fal.nano2-edit";
    check(quote(cover) == 80000 && submitted(cover)["resolution"] == "1K", "Nano Banana 2 edit");
    cover.route = "fal.nano-pro-edit";
    check(quote(cover) == 150000 && submitted(cover)["resolution"] == "1K", "Nano Banana Pro edit");
}
// One line of narration goes out as words, with a sample of the voice that should say it.
void voiceContract(const QString& folder) {
    auto project = Project::create(folder + "/voices.aureon", "Voices");
    const Connection connection{Service::Fal, "Voices", QUrl("https://queue.fal.run"), {}};
    QDir().mkpath(project->folder() + "/Assets");
    const auto recorded = folder + "/line.wav";
    creative::writeStereo(recorded, talk(1, 110));
    const auto sample = QString::fromStdString(media::hashFile(recorded, {}));
    QFile::copy(recorded, project->folder() + "/Assets/" + sample + ".wav");
    const media::Engine engine(folder + "/cache");
    Request line;
    line.route = "fal.narrator";
    line.title = "Line 3";
    line.prompt = "The lamp has burned here for a century.";
    line.account = connection.name;
    line.binding = connection.binding();
    line.seed = 7;
    const auto voice = [&](const QString& name) { line.model = QJsonDocument(QJsonObject{{"voice", name}}).toJson(QJsonDocument::Compact); };
    check(!explain(line).isEmpty(), "A line needs a voice");
    voice("Aria");
    check(!explain(line).isEmpty(), "The film's own voice is a prepared sample");
    voice(sample);
    check(explain(line).isEmpty() && quote(line) == 39 * 40, "A line is priced by its letters");
    check(creative::wordsFor(line, {}) == line.prompt, "Nothing is added to what the narrator says");
    const auto submitted = [&](bool upload) {
        auto jobs = Jobs::open(*project, false);
        const auto id = jobs.approve(line, providers::digest(line), -1);
        jobs.begin(id);
        Scripted wire;
        if (upload)
            wire.replies << json(200, {{"upload_url", "https://v3.fal.media/upload"}, {"file_url", "https://v3.fal.media/voice.wav"}}) << json(200, {});
        wire.replies << json(200, {{"request_id", "line-1"}});
        Remote remote(connection, dummy(), std::make_shared<std::atomic_bool>(true), wire.wire());
        check(remote.submit({project->folder(), jobs.at(id)}, {}).kind == Event::Queued, "The line is accepted");
        check(wire.received.last().url.path() == "/" + route(line.route).endpoint, "Voice endpoint");
        if (upload)
            check(wire.body(0)["content_type"] == "audio/wav" && wire.received.at(1).mime == "audio/wav" && wire.received.at(1).body.startsWith("RIFF"),
                  "The sample goes out as sound");
        jobs.acknowledge(id, "line-1");
        // The finished line comes back as a take of its own, exactly as the service made it.
        QFile finished(recorded);
        check(finished.open(QIODevice::ReadOnly), "Read the finished line");
        wire.replies << json(200, {{"status", "COMPLETED"}, {"request_id", "line-1"}})
                     << json(200, {{"audio", QJsonObject{{"url", "https://v3.fal.media/files/line.wav"}}}});
        const auto update = remote.inspect({project->folder(), jobs.at(id)}, {});
        check(update.kind == Event::Complete && update.url.fileName() == "line.wav", "The finished line is found");
        jobs.downloading(id);
        wire.replies << Reply{200, finished.readAll(), 0};
        const auto take = remote.download({project->folder(), jobs.at(id)}, update.url, engine, {}).take;
        check(take && take->sound && take->suffix == "wav" && take->digest == sample && take->label == "Line 3", "The line is kept unchanged");
        return QJsonDocument::fromJson(wire.received.at(upload ? 2 : 0).body).object();
    };
    check(submitted(true) == QJsonObject{{"text", line.prompt}, {"audio_url", "https://v3.fal.media/voice.wav"}, {"high_quality_audio", true}, {"seed", 7}},
          "Narrator payload");
    line.route = "fal.voices";
    check(!explain(line).isEmpty(), "A ready-made voice has a name");
    voice(readyVoices().first().name);
    check(explain(line).isEmpty() && quote(line) == 39 * 80, "Price of a ready-made voice");
    check(submitted(false) == QJsonObject{{"text", line.prompt}, {"voice", readyVoices().first().name}, {"output_format", "mp3_44100_192"}, {"seed", 7}},
          "Ready-made voice payload");
    line.prompt = QString(1001, 'a');
    check(explain(line).contains("1000"), "A very long line has to be split");
    for (const auto& r : voiceCatalog())
        check(r.task == Task::Voice && offered(r.id) && std::ranges::find(catalog(), r.id, &Route::id) == catalog().end(),
              "Voices never appear among the models that make sounds");
#ifdef Q_OS_MACOS
    // The free voice of this Mac.
    line = {};
    line.route = "local.voice";
    line.title = "Line 3";
    line.prompt = "-The lamp has burned here for a century.";
    check(explain(line).isEmpty() && quote(line) == 0, "This Mac speaks for free");
    Jobs jobs;
    const auto id = jobs.approve(line, providers::digest(line), 0);
    const auto take = creative::localResult({project->folder(), jobs.at(id)}, engine, {}).take;
    check(take && take->sound, "This Mac says a line");
    const auto spoken = creative::materialize(project->folder(), *take, engine, {});
    const double seconds = double(spoken.preview->pcm.size()) / 4 / sampleRate;
    check(seconds > 1 && seconds < 6 && media::pitchOf(spoken.preview->pcm) > 60, "It can be heard");
#endif
}
// One piece of music for a whole film, played by a service from a description.
void scoreContract(const QString& folder) {
    auto project = Project::create(folder + "/music.aureon", "Music");
    const Connection connection{Service::Fal, "Music", QUrl("https://queue.fal.run"), {}};
    const media::Engine engine(folder + "/cache");
    const QJsonObject chunk{{"text", "[Dawn]"}, {"duration_ms", 40500}, {"positive_styles", QJsonArray{"instrumental film score"}}, {"negative_styles", QJsonArray{"vocals"}}, {"context_adherence", "high"}};
    Request score;
    score.route = "fal.score";
    score.title = "Score · Dawn";
    score.prompt = "A promise that is kept.";
    score.account = connection.name;
    score.binding = connection.binding();
    score.seconds = 81;
    const auto plan = [&](const QJsonArray& chunks) { score.model = QJsonDocument(QJsonObject{{"plan", QJsonObject{{"chunks", chunks}}}}).toJson(QJsonDocument::Compact); };
    check(!explain(score).isEmpty(), "Music needs a description");
    plan({chunk});
    check(explain(score).contains("again"), "The description has to be as long as the film");
    auto odd = chunk;
    odd["duration_ms"] = 2000;
    plan({chunk, chunk, odd});
    check(!explain(score).isEmpty(), "A part that cannot be played is not sent");
    plan({chunk, chunk});
    check(explain(score).isEmpty() && score.score() && !score.voice(), "Ready to be played");
    check(quote(score) == 2 * 600000, "Every minute that is begun costs the same");
    score.seconds = 60;
    check(quote(score) == 600000, "A whole minute is one minute");
    score.seconds = 81;
    auto jobs = Jobs::open(*project, false);
    const auto id = jobs.approve(score, providers::digest(score), -1);
    jobs.begin(id);
    Scripted wire;
    wire.replies << json(200, {{"request_id", "score-1"}});
    Remote remote(connection, dummy(), std::make_shared<std::atomic_bool>(true), wire.wire());
    check(remote.submit({project->folder(), jobs.at(id)}, {}).kind == Event::Queued && wire.received.last().url.path() == "/elevenlabs/music/v2.5", "The score is ordered");
    check(wire.body(0) == QJsonObject{{"composition_plan", QJsonObject{{"chunks", QJsonArray{chunk, chunk}}}}, {"output_format", "mp3_48000_192"}}, "Only the description is sent");
    jobs.acknowledge(id, "score-1");
    wire.replies << json(200, {{"status", "COMPLETED"}, {"request_id", "score-1"}}) << json(200, {{"audio", QJsonObject{{"url", "https://v3.fal.media/files/score.wav"}}}});
    const auto update = remote.inspect({project->folder(), jobs.at(id)}, {});
    check(update.kind == Event::Complete && update.url.fileName() == "score.wav", "The finished score is found");
    jobs.downloading(id);
    const auto recorded = folder + "/score.wav";
    creative::writeStereo(recorded, talk(2, 220));
    QFile finished(recorded);
    check(finished.open(QIODevice::ReadOnly), "Read the finished score");
    const auto sound = finished.readAll();
    wire.replies << Reply{200, sound, 0};
    const auto take = remote.download({project->folder(), jobs.at(id)}, update.url, engine, {}).take;
    check(take && take->sound && take->route == "fal.score" && take->digest == QString::fromStdString(media::hashFile(recorded, {})), "It is kept unchanged");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        auto args = app.arguments();
        if (args[1] == "video")
            videoAccounts();
        if (args[1] == "fal")
            falContract();
        if (args[1] == "edit") {
            QTemporaryDir d;
            editingContract(d.path());
        }
        if (args[1] == "voice") {
            QTemporaryDir d;
            voiceContract(d.path());
            scoreContract(d.path());
        }
        if (args[1] == "higgs")
            higgsContract();
        if (args[1] == "media") {
            QTemporaryDir d;
            handling(d.path(), args[2]);
        }
    });
}

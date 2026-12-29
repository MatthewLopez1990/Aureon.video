#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "providers/Connections.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QSemaphore>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUuid>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
struct Memory final : Vault {
    QMap<QString, QByteArray> values;
    void save(const QString& alias, const QByteArray& bytes) override { values.insert(alias, bytes); }
    bool inaccessible = false;
    QByteArray read(const QString& alias) override {
        if (inaccessible)
            throw std::runtime_error("Open your credential vault and try again.");
        return values.value(alias);
    }
    void remove(const QString& alias) override { values.remove(alias); }
};
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 12000), "Project task");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void settled(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy() && !editor.film()->working(); }, 15000),
          "Provider operation finished");
}
QByteArray bytes(QString file) {
    QFile input(file);
    check(input.open(QIODevice::ReadOnly), "Test data read");
    return input.readAll();
}
void matchedModels(const QString& sample) {
    QTemporaryDir dir;
    auto runtime = std::make_shared<Runtime>();
    auto vault = std::make_shared<Memory>();
    runtime->vault = vault;
    std::atomic_int submitted = 0;
    runtime->wire = [&](const Packet&, const media::Work&) {
        ++submitted;
        return Reply{403, {}, 0};
    };
    Studio studio(
        {sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime});
    auto& film = *studio.film();
    studio.createProject("Match", studio.home());
    wait(studio);
    film.saveConnection("fal", "Studio", "", "test-key");
    wait(studio);
    film.setOnline(true);
    film.setBudget(2);
    film.prefer("motion", "fal.animate");
    film.createReference("Character", "Mira", "Red coat.", "local.study");
    settled(studio);
    film.createReference("Set", "Pier", "Blue planks.", "local.study");
    settled(studio);
    film.createReference("Character", "Alex", "Silver scarf.", "local.study");
    settled(studio);
    film.storeShot({}, "At the pier", "Mira and Alex stand on the Pier.", 6);
    wait(studio);
    const auto guided = film.matchVideos("assets", {}, false, true);
    check(guided["rows"].toList().size() == 1 &&
              guided["rows"].toList().first().toMap()["references"].toList().size() == 3 &&
              film.shots().first().toMap()["refs"].toList().isEmpty() && !submitted,
          "Match approved assets to saved text shots for review without a purchase or edit");
    film.discardMatches();
    film.storeShot({}, "Departure", "Mira leaves the Pier.", 6);
    wait(studio);
    const auto consistent = film.matchVideos("assets", {}, false, false, true, "Warm watercolor.");
    const auto linked = consistent["rows"].toList();
    check(linked.size() == 2 && linked[0].toMap()["route"] == linked[1].toMap()["route"] &&
              linked[1].toMap()["prompt"].toString().contains("Warm watercolor.") &&
              linked[1].toMap()["prompt"].toString().contains("stand on the Pier") &&
              !linked[0].toMap()["prompt"].toString().contains("no music", Qt::CaseInsensitive) &&
              !submitted,
          "Continuity shares one affordable model, style and preceding action in review");
    film.discardMatches();
    const auto heard = film.matchVideos("missing", {}, true, true)["rows"].toList();
    check(heard.size() == 2 && std::ranges::all_of(heard, [](const QVariant& row) {
              return row.toMap()["prompt"].toString().contains("No music, no score.");
          }),
          "Shots made with sound are all asked for natural sound without a score");
    film.discardMatches();
    film.shareDirection("Pale winter light", "A calm older woman", true);
    wait(studio);
    check(film.sharedDirection()["look"] == "Pale winter light" && film.sharedDirection()["music"].toBool() &&
              film.resolve("Mira waits.", "fal.kling", true)["direction"].toString().contains("Pale winter light") &&
              !film.resolve("Mira waits.", "fal.kling", true)["direction"].toString().contains("No music"),
          "The film's own look and sound rule go with every shot, and the preview shows them");
    film.shareDirection({}, {}, false);
    wait(studio);
    film.createReference("Style", "Paper wash", "Indigo", "local.study");
    settled(studio);
    const auto style = film.assets().last().toMap()["id"].toString();
    const auto styled = film.matchVideos("missing", {}, false, false, true, "Cool morning.", style);
    check(styled["rows"].toList().size() == 2 && !styled["token"].toString().isEmpty() &&
              std::ranges::all_of(
                  styled["rows"].toList(),
                  [](const QVariant& item) {
                      return item.toMap()["references"].toList().first().toMap()["kind"] == "Style" &&
                             item.toMap()["prompt"].toString().contains("Paper wash");
                  }) &&
              !submitted && film.shots().first().toMap()["refs"].toList().isEmpty(),
          "One approved look can be reviewed on every shot without changing saved directions");
    film.discardMatches();
    film.archive(film.shots().last().toMap()["id"].toString());
    wait(studio);
    film.archive(film.shots().first().toMap()["id"].toString());
    wait(studio);
    film.setTextPlan(true);
    film.planShots("Mira greets Alex on the Pier.", "quick", "", 1, 1, 6);
    wait(studio);
    const auto textMatch = film.matchVideos("draft", {}, false, false)["rows"].toList();
    check(textMatch.size() == 1 && textMatch.first().toMap()["references"].toList().isEmpty() &&
              film.suggestion()["shots"].toList().first().toMap()["refs"].toList().isEmpty(),
          "Text planning skips existing images in review and matching");
    film.discardSuggestion();
    film.setTextPlan(false);
    film.prefer("motion", "fal.animate");
    film.planShots("Mira greets Alex on the Pier.", "quick", "", 1, 1, 6);
    wait(studio);
    const auto ensemble = film.matchVideos("draft", {}, false, false);
    auto cast = ensemble["rows"].toList().first().toMap();
    check(cast["route"] == "fal.kling4-reference" && cast["references"].toList().size() == 3 &&
              cast["prompt"].toString().contains("@Image1") &&
              cast["prompt"].toString().contains("@Image3") && ensemble["price"] == "$1.41",
          "Match indexed ensemble inputs under the full limit");
    check(film.matchVideos("draft", {}, false, true)["price"] == "$0.60",
          "Offer an economical multi-reference choice");
    const auto draft = film.suggestion()["shots"].toList().first().toMap();
    check(!film.setDraftDirection(0, "Close on @Unknown.face").isEmpty() &&
              film.suggestion()["shots"].toList().first().toMap() == draft,
          "Invalid direction preserves the draft");
    check(film.setDraftDirection(0, "Animate this image of Mira.").isEmpty(),
          "Edit a shot before purchase");
    auto start = film.matchVideos("draft", {}, false, false);
    check(start["rows"].toList().first().toMap()["route"] == "fal.ltx-start",
          "Honor an explicit opening still");
    check(film.editDraftShot(0, "Low tide", "Pier", "Mira watches Alex.", 6).isEmpty(),
          "Pin the exact direction without automatic references");
    auto plain = film.matchVideos("draft", {}, false, false)["rows"].toList().first().toMap();
    check(plain["references"].toList().empty() && plain["route"] == "fal.ltx" &&
              film.suggestion()["shots"].toList().first().toMap()["scene"] == "Pier",
          "Removed assets stay removed even when named and rematched");
    check(film.editDraftShot(0, "Low tide", "Pier", "Mira watches @Alex.front.", 6).isEmpty() &&
              film.matchVideos("draft", {}, false, false)["rows"]
                      .toList()
                      .first()
                      .toMap()["references"]
                      .toList()
                      .size() == 1,
          "Explicitly attach one asset");
    film.discardSuggestion();
    const auto before = film.jobs().size();
    film.planShots("Mira steps onto the Pier. The tide rises.", "quick", "", 1, 2, 5);
    wait(studio);
    film.setDraftShotSeconds(1, 6);
    auto review = [&] { return film.matchVideos("draft", {}, false, false); };
    auto plan = review();
    const auto rows = plan["rows"].toList();
    check(rows.size() == 2 && rows[0].toMap()["route"] == "fal.wan-reference-hd" &&
              rows[0].toMap()["references"].toList().size() == 2 &&
              rows[1].toMap()["route"] == "fal.ltx" && plan["price"] == "$0.86" &&
              film.jobs().size() == before && !submitted && film.shots().isEmpty(),
          "Match reference scene and landscape separately using all original pins without sending");
    const auto token = plan["token"].toString();
    check(!token.isEmpty() && film.defaults()["motion"] == "fal.animate",
          "Review keeps the manual model");
    film.setBudget(.80);
    film.generateMatched(token);
    check(!studio.error().isEmpty() && !studio.busy() && !submitted, "Stale match is never submitted");
    studio.clearError();
    auto budgetPlan = review();
    check(budgetPlan["price"] == "$0.68" &&
              budgetPlan["rows"].toList()[1].toMap()["route"] == "fal.veo-lite",
          "Budget applies to the whole board including the reference shot");
    film.setBudget(.67);
    check(review()["token"].toString().isEmpty() && !review()["issue"].toString().isEmpty(),
          "Do not drop a reference or raise spending to force a match");
    film.setBudget(2);
    check(film.matchVideos("draft", {}, true, false)["token"].toString().isEmpty(),
          "A request for native audio cannot quietly lose sound");
    auto approved = review();
    vault->inaccessible = true;
    film.generateMatched(approved["token"].toString());
    settled(studio);
    check(!submitted && film.shots().size() == 2 && film.suggestion().isEmpty() &&
              film.jobs().size() == before + 2,
          "Only approval creates the full set of shot cards and jobs");
    auto jobs = Jobs::open(*Project::open(studio.folder().toLocalFile()), false);
    check(jobs.entries[before].request.route == "fal.wan-reference-hd" &&
              jobs.entries[before].request.references.size() == 2 &&
              jobs.entries.last().request.route == "fal.ltx",
          "Approved routes survive in the queue");
    const auto id = film.shots().last().toMap()["id"].toString();
    auto single = film.matchVideos("shot", id, true, true);
    check(single["rows"].toList().size() == 1 && single["price"] == "$0.30",
          "A single economical shot accounts for sound pricing");
    const auto sourceCard = film.shots().first().toMap();
    film.variant(sourceCard["id"].toString(), "Alternate", "Camera rises.", true);
    settled(studio);
    check(film.shots().size() == 3 && film.shots().last().toMap()["refs"].toList().size() == 2 &&
              film.shots().first().toMap() == sourceCard,
          "Duplicate preserves locked angles and original shot");
    film.setAspectRatio("21:9");
    wait(studio);
    check(film.matchVideos("missing", {}, false, false)["token"].toString().isEmpty(),
          "No invented aspect support for a mixed board");
    film.setOnline(false);
    check(film.matchVideos("shot", id, false, false)["token"].toString().isEmpty() && !submitted,
          "Offline review has no paid fallback");
}
void interruptDispatch(const QString& fixture, const QString& mode) {
    QTemporaryDir dir;
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    std::atomic_int calls = 0;
    runtime->wire = [&](const Packet&, const media::Work&) {
        ++calls;
        return Reply{0, {}, 0};
    };
    Studio studio(
        {fixture, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime});
    auto& film = *studio.film();
    studio.createProject("Unsent", studio.home());
    wait(studio);
    film.saveConnection("fal", "Test", {}, "test-key");
    wait(studio);
    film.setOnline(true);
    check(film.referenceRoute()["id"] == "fal.wan-reference",
          "Connected fal account offers Wan 2.7 References as the reference route");
    film.setBudget(1);
    bool triggered = false;
    const auto connection = QObject::connect(&studio, &Studio::jobsChanged, &studio, [&] {
        if (triggered || !studio.busy() || film.jobs().empty() ||
            !film.jobs().first().toMap()["waiting"].toBool())
            return;
        triggered = true;
        if (mode == "offline")
            film.setOnline(false);
        else if (mode == "stop")
            film.stopBatch();
        else
            film.setBudget(0);
    });
    film.createReference("Character", "Unsent", "Blond hair", "fal.flux");
    const auto idle = QTest::qWaitFor([&] { return !studio.busy() && !film.working(); }, 3000);
    QObject::disconnect(connection);
    check(triggered && idle && !calls && film.spending()["reserved"] == "$0.00" &&
              film.jobs().size() == 3 &&
              std::ranges::all_of(
                  film.jobs(), [](const QVariant& item) { return item.toMap()["cancelled"].toBool(); }),
          ("Revoking permission during dispatch must release all unsent work (" + mode + ")")
              .toStdString());
}
void catalogPicture(const QString& fixture) {
    QTemporaryDir dir;
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    QBuffer photo;
    QImage picture(128, 128, QImage::Format_RGB32);
    picture.fill(Qt::cyan);
    check(photo.open(QIODevice::WriteOnly) && picture.save(&photo, "PNG"),
          "Prepare a live model result");
    std::atomic_int calls = 0;
    runtime->wire = [&](const Packet& packet, const media::Work&) {
        if (packet.url.host() == "api.fal.ai") {
            if (packet.url.query().contains("expand="))
                return Reply{200, R"({"models":[{"endpoint_id":"lab/new-image"}]})"};
            return Reply{
                200,
                R"({"models":[{"endpoint_id":"lab/new-image","metadata":{"category":"text-to-image","status":"active"}}],"has_more":false})"};
        }
        if (packet.method == "POST") {
            const auto sent = QJsonDocument::fromJson(packet.body).object();
            check(packet.url.toString() == "https://queue.fal.run/lab/new-image" &&
                      sent["quality"] == "fine" && sent["prompt"].toString().contains("Evening"),
                  "Dispatch the configured model and asset prompt");
            ++calls;
            return Reply{200, R"({"request_id":"catalog1"})"};
        }
        if (packet.url.host() == "v3.fal.media")
            return Reply{200, photo.data()};
        if (packet.url.path().endsWith("/status"))
            return Reply{200, R"({"status":"COMPLETED"})"};
        return Reply{200, R"({"image":{"url":"https://v3.fal.media/frame.png"}})"};
    };
    Studio studio(
        {fixture, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime});
    auto& film = *studio.film();
    studio.createProject("Catalog", studio.home());
    wait(studio);
    film.saveConnection("fal", "Example", {}, "test-key");
    wait(studio);
    film.setOnline(true);
    film.fetchFalPage("text-to-image", {});
    wait(studio);
    film.prepareFalModel("lab/new-image", "text-to-image");
    wait(studio);
    check(film.configureFalModel("lab/other", "{}").contains("error"),
          "Only configure the selected model");
    const auto id =
        film.configureFalModel("lab/new-image", R"({"prompt":"$prompt","quality":"fine"})")["id"]
            .toString();
    film.prefer("image", id);
    check(!id.isEmpty() && film.defaults()["image"] == id &&
              film.estimate(id, 1)["budgetBlocked"].toBool(),
          "Selection preserves the zero budget");
    film.setBudget(-1);
    film.createReference("Style", "Evening", "Evening light", id);
    settled(studio);
    check(calls == 1 && film.assets().first().toMap()["approved"] == 1, "Import one generated image");
    const auto project = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(project);
    wait(studio);
    check(film.jobs().first().toMap()["endpoint"] == "lab/new-image" && calls == 1 &&
              film.defaults()["image"] != id,
          "Reopen the receipt without replaying custom settings");
    // The video model in use is the exception: it stays until someone chooses another.
    const QString video = "fal.live.video.plain/lab/new-video";
    const auto keep = [&](const QVariant& input) {
        QSettings(dir.filePath("prefs.ini"), QSettings::IniFormat)
            .setValue("connection/live/motion", QVariantMap{{"id", video}, {"input", input}});
        Studio again({fixture, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"),
                      runtime});
        again.openProject(project);
        wait(again);
        return again.film()->defaults()["motion"].toString();
    };
    studio.closeProject();
    wait(studio);
    check(keep(R"({"prompt":"$prompt"})") == video, "Keep a video model from the online catalog");
    check(keep("not a template") != video && calls == 1,
          "Ignore a saved model that can no longer be used");
}
void simultaneousPictures(const QString& fixture) {
    QTemporaryDir dir;
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    QSemaphore finish;
    std::atomic_int submitted = 0, cancelled = 0;
    QBuffer photo;
    QImage image(80, 64, QImage::Format_RGB32);
    image.fill(Qt::cyan);
    check(photo.open(QIODevice::WriteOnly) && image.save(&photo, "PNG"), "Prepare identical responses");
    const auto output = photo.data();
    runtime->wire = [&](const Packet& packet, const media::Work& work) {
        if (packet.method == "POST") {
            int ticket = ++submitted;
            for (int tries = 0; !finish.tryAcquire(1, 10); ++tries) {
                work.check();
                if (tries >= 500)
                    return Reply{500, {}, 0};
            }
            return Reply{200,
                         QByteArray("{\"request_id\":\"image-") + QByteArray::number(ticket) + "\"}", 0};
        }
        if (packet.method == "PUT") {
            ++cancelled;
            return Reply{200, R"({"status":"OK"})", 0};
        }
        if (packet.url.host() == "v3.fal.media")
            return Reply{200, output, 0};
        if (packet.url.path().endsWith("/status"))
            return Reply{200, R"({"status":"COMPLETED"})", 0};
        return Reply{200, R"({"images":[{"url":"https://v3.fal.media/frame.png"}]})", 0};
    };
    Studio studio(
        {fixture, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime});
    auto& film = *studio.film();
    studio.createProject("Concurrent images", studio.home());
    wait(studio);
    film.saveConnection("fal", "Test", "", "test-key");
    wait(studio);
    film.prefer("motion", "fal.animate");
    check(!film.online() && film.defaults()["motion"] != "fal.animate",
          "Stay offline after choosing a saved service");
    film.setOnline(true);
    check(film.defaults()["motion"] == "fal.animate",
          "Reconnect to the selected model, not just the first model");
    film.setBudget(1);
    film.saveConnection("fal", "Second account", {}, "another-test-key");
    wait(studio);
    check(film.defaults()["motion"] == "fal.animate",
          "Adding an account preserves an intentional model selection");
    film.selectAccount("fal", "Test");
    check(film.defaults()["motion"] == "fal.animate",
          "Switching within one service preserves the model");
    QTimer clock;
    int beats = 0;
    QObject::connect(&clock, &QTimer::timeout, [&] { ++beats; });
    clock.start(10);
    auto score = [](const QVariantList& choices, const QString& id) {
        for (const auto& option : choices)
            if (option.toMap()["id"] == id)
                return option.toMap()["elo"].toInt();
        return -1;
    };
    check(score(film.choices("motion"), "fal.muse2") == 1260 &&
              score(film.videoCatalog(), "fal.muse2-start") == 1185 &&
              score(film.choices("motion"), "fal.kling4-reference") == 0 &&
              score(film.choices("motion"), "fal.kling") == 0 &&
              score(film.choices("image"), "fal.nano2") == 1145 &&
              score(film.choices("image"), "fal.flux") == 743,
          "Show exact per-task Elo and leave unmatched variants unrated");
    check(film.estimate("fal.nano3", 1)["budgetBlocked"].toBool() &&
              film.estimate("fal.nano2", 2)["price"] == "$0.16",
          "Unpriced image models remain blocked under a limit while priced requests reserve per image");
    check(film.choices("motion").size() == 25 && film.videoCatalog().size() == 49 &&
              score(film.choices("motion"), "local.canvas") == 0 &&
              std::ranges::none_of(
                  film.choices("motion"),
                  [](const QVariant& row) { return row.toMap()["id"] == "local.motion"; }),
          "All motion modes are discoverable, unrelated example footage is excluded");
    film.createReference("Character", "River", "Blue jacket and red scarf.", "fal.flux");
    check(QTest::qWaitFor([&] { return submitted == 3 && !studio.busy(); }, 1800),
          "Front, back and profile should all be submitted before any response");
    const auto actor = film.assets().first().toMap().value("id").toString();
    check(film.working() && film.batch()["active"] == 3, "Three independent in-flight views");
    film.storeScript("Still typing while frames render.");
    wait(studio);
    film.createReference("Style", "Autumn", "Low light", "fal.flux");
    check(QTest::qWaitFor([&] { return submitted == 4 && !studio.busy(); }, 2000),
          "Another reference can start during generation");
    check(film.assets().size() == 2 && film.jobs().size() == 4 && film.batch()["active"] == 4 &&
              film.spending()["reserved"] == "$0.024" && beats > 0,
          "Responsive editing and full reservation while all four calls wait");
    film.directView(actor, "Front", "New instructions", {});
    check(studio.error().contains("pending") && !studio.busy(),
          "Cannot change a pending view under an active result");
    studio.clearError();
    film.editAsset(actor, "River", "New notes without optional angles");
    check(studio.error().contains("pending") && !studio.busy(),
          "Whole-asset edits wait for active requests");
    studio.clearError();
    film.generateViews(actor, "fal.flux", "Front");
    check(studio.error().contains("pending") && submitted == 4,
          "Duplicate angle rejected without a duplicate charge");
    studio.clearError();
    const auto rows = film.jobs();
    const auto profile =
        std::ranges::find_if(rows, [](const QVariant& row) { return row.toMap()["view"] == "Profile"; });
    check(profile != rows.end(), "Find profile request");
    film.cancelJob(profile->toMap()["id"].toString());
    wait(studio);
    finish.release(4);
    settled(studio);
    check(studio.error().isEmpty(), studio.error().toStdString());
    check(film.batch()["ready"] == 3 && cancelled == 1,
          "Cancelling an individual view leaves unrelated work intact");
    check(film.views(actor)[0].toMap()["approved"].toBool() &&
              film.views(actor)[2].toMap()["approved"].toBool() &&
              film.views(actor)[1].toMap()["number"] == 0 &&
              film.assets().last().toMap()["approved"] == 1,
          "Identical concurrent media results are deduplicated without losing a view");
    check(film.script() == "Still typing while frames render." && !film.working(),
          "Out-of-order results do not overwrite unrelated edits");
    const auto project = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(project);
    wait(studio);
    check(film.jobs().size() == 4 && submitted == 4 && film.assets().first().toMap()["approved"] == 2,
          "All active results reopen without repeated work");
}
void batchLimits(const QString& fixture) {
    QTemporaryDir root;
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    std::atomic_int submissions = 0;
    QSemaphore respond;
    runtime->wire = [&](const Packet& packet, const media::Work&) {
        check(packet.method == "POST" && packet.url.host() == "queue.fal.run",
              "Only submit to the selected provider");
        ++submissions;
        respond.tryAcquire(1, 4000);
        return Reply{0, {}, 0};
    };
    Studio studio({fixture, root.filePath("movies"), root.filePath("cache"),
                   root.filePath("settings.ini"), runtime});
    auto& film = *studio.film();
    studio.createProject("Seascape", studio.home());
    wait(studio);
    film.saveConnection("fal", "Personal", "", "test-key");
    wait(studio);
    film.setOnline(true);
    const auto small = film.estimate("fal.flux", 3);
    const auto video = film.estimate("fal.kling", 1, 5);
    check(small["suggestedLimit"] == 0.25 && video["suggestedLimit"] == 0.42 &&
              small["budgetBlocked"].toBool() && film.budget() == 0 && !submissions,
          "Offer a quarter or the real cost, whichever is higher, without enabling paid work");
    check(!film.estimate("local.story", 1, 5)["budgetBlocked"].toBool() &&
              film.estimate("local.story", 1, 5)["issue"].toString().isEmpty(),
          "No-spend mode still permits local video previews");
    film.setBudget(.01);
    check(film.estimate("fal.flux", 3)["issue"].toString().contains("limit"),
          "The generation action explains that the whole batch is over budget");
    film.createReference("Character", "Sailor", "Red scarf.", "fal.flux");
    settled(studio);
    check(!studio.error().isEmpty() && film.assets().isEmpty() && film.jobs().isEmpty() &&
              submissions == 0,
          "No work, partial card or partial reservation over budget");
    studio.clearError();
    film.setBudget(1.);
    film.addAsset("Character", "Sailor", "Red scarf.");
    wait(studio);
    const auto subject = film.assets().first().toMap()["id"].toString();
    film.generateViews(subject, "fal.flux", "Back");
    check(QTest::qWaitFor([&] { return submissions == 1 && !studio.busy(); }, 2000), "Back in flight");
    film.generateViews(subject, "fal.flux");
    check(QTest::qWaitFor([&] { return submissions == 3 && !studio.busy(); }, 2000),
          "Every slot submitted");
    {
        const auto project = Project::open(studio.folder().toLocalFile());
        const auto jobs = Jobs::open(*project, false);
        check(jobs.entries.size() == 3 && jobs.exposure().reserved == 18000 &&
                  std::ranges::all_of(jobs.entries,
                                      [](const Job& job) { return job.phase == Phase::Submitting; }),
              "Every estimate and attempt was committed before any reply");
    }
    respond.release(3);
    settled(studio);
    const auto jobs = film.jobs();
    check(submissions == 3 && jobs.size() == 3 &&
              std::ranges::all_of(jobs,
                                  [](const QVariant& v) { return v.toMap()["uncertain"].toBool(); }) &&
              film.spending()["reserved"] == "$0.018",
          "A dropped connection must retain every in-flight reservation");
    const auto id = film.assets().first().toMap()["id"].toString();
    film.generateViews(id, "fal.flux");
    check(submissions == 3 && studio.error().contains("pending"),
          "An uncertain image cannot be purchased again");
    studio.clearError();
    film.setTargetSeconds(90);
    film.prefer("image", "fal.flux");
    film.prefer("motion", "fal.kling");
    const auto goal = film.forecast();
    check(goal["images"] == 0 && goal["seconds"] == 11,
          "Forecast counts still-unfilled views but does not charge a pending request twice");
}
void exercise(QString fixture) {
    QTemporaryDir temp;
    auto store = std::make_shared<Memory>();
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = store;
    std::atomic_int submits = 0, reads = 0;
    QString folder;
    const auto source = bytes(fixture);
    const auto token = QUuid::createUuid().toString(QUuid::Id128);
    const auto response = [](QJsonObject data) {
        return Reply{200, QJsonDocument(data).toJson(QJsonDocument::Compact), 0};
    };
    runtime->wire = [&](const Packet& packet, const media::Work&) {
        if (packet.url.host() == "v3.fal.media") {
            check(packet.authorization.isEmpty(), "No token leaves the provider host");
            const auto saved = Jobs::open(*Project::open(folder), false).entries.last();
            check(!saved.remote.isEmpty() && saved.phase == Phase::Downloading,
                  "A verified receipt must be durable before downloading the media");
            return Reply{200, source, 0};
        }
        check(packet.authorization == "Key " + token.toUtf8(), "Token obtained from injected vault");
        auto reader = Project::open(folder);
        auto disk = Jobs::open(*reader, false);
        if (packet.method == "POST") {
            ++submits;
            check(disk.entries.last().phase == Phase::Submitting, "Operation committed before submit");
            if (submits == 1)
                return Reply{0, {}, 0};
            return response({{"request_id", "known-id"}});
        }
        ++reads;
        const auto& last = disk.entries.last();
        if (packet.url.path().contains("/manual-receipt"))
            check(last.phase == Phase::Uncertain && last.remote.isEmpty() && packet.method == "GET",
                  "Manually entered IDs are read-only until verified");
        else
            check(last.remote == "known-id", "Provider-issued receipt saved before status request");
        if (packet.url.path().endsWith("/status"))
            return response({{"status", "COMPLETED"}});
        return response({{"video", QJsonObject{{"url", "https://v3.fal.media/take.mp4?expires=1000"}}}});
    };
    Paths paths{fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/settings.ini",
                runtime};
    Studio app(paths);
    auto& film = *app.film();
    app.createProject("Cloud", app.home());
    wait(app);
    folder = app.folder().toLocalFile();
    check(!film.online() && submits == 0, "Offline first");
    film.saveConnection("fal", "Director", "", token);
    wait(app);
    film.storeShot({}, "Clouds", "A rain cloud forming over a field.", 5);
    wait(app);
    const auto id = film.shots().first().toMap()["id"].toString();
    check(!film.online() && !film.accounts().isEmpty() && store->values.size() == 1,
          "Saving a secret grants no traffic");
    film.setOnline(true);
    film.setBudget(2.00);
    store->inaccessible = true;
    film.planMotion(id, "fal.kling", "", 1, false);
    film.approveReview();
    settled(app);
    check(submits == 0 && film.spending()["reserved"] == "$0.00" &&
              film.jobs().first().toMap()["status"] == "Failed" &&
              film.jobs().first().toMap()["issue"].toString().contains("vault"),
          "A locked vault fails before transmission with no budget held");
    store->inaccessible = false;
    film.planMotion(id, "fal.kling", "", 1, false);
    check(film.review()["account"] == "Director" && film.review()["remote"].toBool() && submits == 0,
          "Review identifies account without submitting");
    film.setBudget(.10);
    check(film.review().isEmpty(), "Change in approval scope discards review");
    film.planMotion(id, "fal.kling", "", 1, false);
    check(film.review()["issue"].toString().contains("limit"), "Insufficient budget blocks generation");
    film.discardReview();
    film.setBudget(2.);
    film.planMotion(id, "fal.kling", "", 1, false);
    film.approveReview();
    settled(app);
    check(submits == 1 && film.jobs().first().toMap()["uncertain"].toBool(),
          "Ambiguous submit was sent exactly once");
    film.generateVideos("fal.kling", id, {}, false);
    check(app.error().contains("Clouds") && app.error().contains("Request ID") &&
              app.error().contains("Kling") && submits == 1,
          "Duplicate prevention names the shot, existing model and recovery action");
    app.clearError();
    const auto uncertain = film.jobs().first().toMap()["id"].toString();
    app.closeProject();
    wait(app);
    app.openProject(QUrl::fromLocalFile(folder));
    wait(app);
    check(submits == 1 && reads == 0 && film.jobs().first().toMap()["uncertain"].toBool(),
          "No automatic external activity on restart");
    film.setOnline(true);
    film.checkReceipt(uncertain, "manual-receipt");
    settled(app);
    check(submits == 1 && reads == 2 && film.takes().size() == 1 && !app.occupied(),
          "Reconciliation only reads result");
    film.planMotion(id, "fal.kling", "", 2, false);
    film.approveReview();
    settled(app);
    check(submits == 2 && film.takes().size() == 2 && app.clipCount() == 0,
          "Second take queued separately");
    check(!bytes(paths.preferences).contains(token.toUtf8()) &&
              !bytes(folder + "/project.sqlite").contains(token.toUtf8()),
          "Neither portable projects nor plain settings contain credentials");
    film.setOnline(false);
    auto previous = submits.load();
    film.planMotion(id, "fal.kling", "", 1, false);
    check(film.review().isEmpty() && submits == previous, "Offline switch is enforced even outside QML");
    app.clearError();
    film.removeConnection("fal", "Director");
    wait(app);
    check(store->values.isEmpty(), "Disconnect removes credentials");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        for (const auto& mode : {"stop", "cap", "offline"})
            interruptDispatch(app.arguments()[1], mode);
        catalogPicture(app.arguments()[1]);
        matchedModels(app.arguments()[1]);
        simultaneousPictures(app.arguments()[1]);
        batchLimits(app.arguments()[1]);
        exercise(app.arguments()[1]);
    });
}

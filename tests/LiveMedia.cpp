// Manual macOS integration check. Not part of a normal application or CTest run.
// Requires an explicitly enabled test build, a fresh private scratch folder and interactive
// authorization for each paid/plan action. Never emit credentials, account labels, or URLs.
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <cmath>

namespace {
using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
using media::ensure;
void note(const QString& text) {
    QTextStream(stdout) << text << Qt::endl;
}
QString marker(const QString& name) {
    return QDir::current().filePath(name + ".requested");
}
void once(const QString& name) {
    QFile lock(marker(name));
    ensure(lock.open(QIODevice::NewOnly | QIODevice::WriteOnly) && lock.write("1") == 1 && lock.flush(),
           "Already requested. Check existing output or provider history.");
}
void waitForWork(Studio& studio) {
    QElapsedTimer elapsed;
    elapsed.start();
    QString last;
    while (studio.busy() || studio.film()->working()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 60);
        QThread::msleep(20);
        const auto jobs = studio.film()->jobs();
        if (!jobs.isEmpty()) {
            const auto status = jobs.first().toMap()["status"].toString();
            if (status != last) {
                note(status);
                last = status;
            }
        }
        ensure(elapsed.elapsed() < 900000, "Provider wait ended. Do not submit again.");
    }
    ensure(studio.error().isEmpty(), studio.error());
}
void savedSettings(const QString& destination) {
    const auto source =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/studio.ini";
    QSettings original(source, QSettings::IniFormat);
    QSettings isolated(destination, QSettings::IniFormat);
    const auto plan = original.value("connection/plans/chatgpt").toMap();
    auto fal = Connections(original).get(Service::Fal);
    Connections(isolated).remember(fal);
    isolated.setValue("connection/plans/chatgpt", plan);
    isolated.setValue("connection/online", true);
    isolated.sync();
    ensure(isolated.status() == QSettings::NoError, "Cannot save the private test settings.");
    note(plan["images"].toBool() ? "PLAN_IMAGE_CONFIGURED" : "NO_PLAN_IMAGE");
}
void preflight(Runtime& backend, const QString& preferences) {
    QSettings local(preferences, QSettings::IniFormat);
    const auto account = Connections(local).get(Service::Fal);
    auto auth = backend.vault->read(account.identity);
    ensure(!auth.isEmpty(), "No active video key.");
    const auto& r = route("fal.animate");
    ensure(r.service == Service::Fal && r.unitCost == 84000 && r.unit == "second" &&
               r.endpoint == "fal-ai/kling-video/v3/standard/image-to-video",
           "Model or price changed.");
    Packet request{QUrl("https://api.fal.ai/v1/models/pricing?endpoint_id=" + r.endpoint),
                   "GET",
                   "Key " + auth,
                   {}};
    auto reply = backend.wire(request, {});
    note(QString("PRICE_HTTP %1").arg(reply.status));
    auto prices = QJsonDocument::fromJson(reply.body).object()["prices"].toArray();
    for (const auto& entry : prices) {
        const auto row = entry.toObject();
        if (row["endpoint_id"].toString() != r.endpoint)
            continue;
        auto price = row["unit_price"].toDouble(-1);
        const auto unit = row["unit"].toString();
        const auto currency = row["currency"].toString();
        note(QString("PRICE %1 %2 per %3").arg(price).arg(currency, unit));
        ensure(currency == "USD" && (unit == "second" || unit == "seconds") && price > 0. &&
                   price * 3 <= .50,
               "No suitable three-second rate. No video was submitted.");
        return;
    }
    throw std::runtime_error("Price lookup did not list the selected model.");
}
void protect(Runtime& backend, bool video) {
    backend.wire = [send = backend.wire, video](const Packet& p, const media::Work& work) {
        if (p.method == "POST" && p.url.host() == "queue.fal.run") {
            const auto body = QJsonDocument::fromJson(p.body).object();
            ensure(video && p.url.path() == "/fal-ai/kling-video/v3/standard/image-to-video" &&
                       body["duration"] == "3" && body["generate_audio"] == false &&
                       body["start_image_url"].isString() && !body["prompt"].toString().isEmpty(),
                   "Unexpected chargeable request.");
            const QJsonObject item{{"endpoint_id", p.url.path().mid(1)}, {"input", body}};
            const QJsonObject quote{{"items", QJsonArray{item}}};
            const Packet request{
                QUrl("https://api.fal.ai/v1/models/pricing/estimate?expand=account_pricing"), "POST",
                p.authorization, QJsonDocument(quote).toJson(QJsonDocument::Compact)};
            const auto estimate = send(request, work);
            const auto details = QJsonDocument::fromJson(estimate.body).object();
            note(QString("ESTIMATE_HTTP %1").arg(estimate.status));
            if (estimate.status == 200 && details["status"] == "complete") {
                const auto total = details["cost_total"].toVariant().toDouble();
                const auto subtotal = details["cost_subtotal"].toVariant().toDouble();
                ensure(details["currency"] == "USD" && total > 0 && total <= .50 && subtotal <= .50,
                       "Request estimate outside the selected cap.");
                note(QString("USD_ESTIMATE %1, subtotal %2").arg(total).arg(subtotal));
            } else {
                ensure(details["cost_total"].toVariant().toDouble() <= .50 &&
                           details["cost_subtotal"].toVariant().toDouble() <= .50,
                       "Price above cap.");
                note("Using checked three-second unit ceiling");
            }
            once("video");
            note("ONE_VIDEO_SUBMIT");
        } else {
            ensure(p.method == "GET" ||
                       (video &&
                        (p.method == "PUT" || (p.method == "POST" && p.url.host() == "rest.fal.ai" &&
                                               p.url.path() == "/storage/upload/initiate"))),
                   "Unexpected request.");
        }
        auto reply = send(p, work);
        if (p.method == "POST" || reply.status >= 400)
            note(p.method + " HTTP " + QByteArray::number(reply.status));
        return reply;
    };
}
void testImage(Studio& studio) {
    auto& film = *studio.film();
    ensure(film.defaults().contains("image") && !QFile::exists(marker("image")),
           "Image already requested.");
    studio.createProject("Harbor", studio.home());
    waitForWork(studio);
    film.setBudget(0);
    film.addAsset(
        "Set", "Sailboat",
        "A landscape 16:9 cinematic photograph of exactly one small white folded paper sailboat "
        "with one bright scarlet-red triangular sail. Side view, bow pointing right. The boat "
        "sits in the left third of a still turquoise alpine lake. Its reflection and a few ripples. "
        "A distant ridge of dark pines along the upper third, pale sky and warm morning sidelight. "
        "Leave wide open water to the right. No people, lettering or other boats.");
    waitForWork(studio);
    auto id = film.assets().first().toMap().value("id").toString();
    once("image");
    film.generateViews(id, "chatgpt.image", "Wide");
    waitForWork(studio);
    const auto views = film.views(id);
    ensure(!views.isEmpty() && views.first().toMap()["approved"].toBool(),
           "No ready image. Check plan usage.");
    const auto path = views.first().toMap()["image"].toUrl().toLocalFile();
    ensure(QFile::copy(path, "Harbor.png"), "Image stayed in the test project.");
    note("ONE_IMAGE_OK");
}
void testMovie(Studio& studio, bool resume) {
    auto& film = *studio.film();
    studio.openProject(QUrl::fromLocalFile(QDir(studio.home().toLocalFile()).filePath("Harbor.aureon")));
    waitForWork(studio);
    if (resume) {
        const auto jobs = film.jobs();
        ensure(!jobs.isEmpty() && jobs.first().toMap()["canResume"].toBool(),
               "No known receipt to inspect.");
        film.resumeJob(jobs.first().toMap()["id"].toString());
    } else {
        ensure(film.jobs().size() == 1 && !QFile::exists(marker("video")), "Do not repeat the request.");
        film.setBudget(.50);
        const auto estimate = film.estimate("fal.animate", 1, 3);
        ensure(estimate["cost"].toLongLong() > 0 && estimate["cost"].toLongLong() <= 500000 &&
                   estimate["issue"].toString().isEmpty(),
               "Price or permission changed.");
        film.createShotVideo(
            {}, "Crossing",
            "Locked-off camera. The single white paper boat with its one red triangular sail "
            "glides steadily from left to right across the water, moving from the left third toward "
            "the right third of the frame. A subtle wake trails behind it. The shoreline, pines "
            "and framing stay fixed. Continuous shot, no cuts or zoom. Preserve the shape and colors. "
            "@Sailboat.wide",
            3, "fal.animate");
    }
    waitForWork(studio);
    ensure(film.takes().size() == 1, "No ready video. Check the saved job status.");
    const auto project = Project::open(studio.folder().toLocalFile());
    const auto book = creative::Book::open(*project);
    const auto& item = book.takes.first();
    ensure(QFile::copy(creative::takePath(project->folder(), item.digest, item.suffix), "Crossing.mp4"),
           "Video stayed in the test project.");
    ensure(book.shots.size() == 1 && !book.shots.first().choice.isEmpty(), "Take was not selected.");
    film.planAssembly(true);
    waitForWork(studio);
    ensure(studio.ready() && studio.clipCount() == 1, "Unable to place the verified take.");
    studio.exportMovie(QUrl::fromLocalFile(QDir::current().filePath("Timeline.mp4")));
    QElapsedTimer elapsed;
    elapsed.start();
    while (studio.exporting() && elapsed.elapsed() < 90000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(30);
    }
    ensure(QFile::exists("Timeline.mp4") && studio.error().isEmpty(), "Export failed.");
    note(QString("ONE_VIDEO_OK, %1 timeline frames").arg(studio.duration()));
}
} // namespace

int runConnectedMedia(const QString& step) {
    try {
        QDir location(QCoreApplication::applicationDirPath());
        for (int i = 0; i < 4; ++i)
            ensure(location.cdUp(), "Missing temporary app location.");
        const auto path = location.canonicalPath();
        ensure(path.startsWith(QDir::homePath() + "/Library/Caches/video.aureon.build/connected-090.") &&
                   QFileInfo(path).ownerId() == QFileInfo(QDir::homePath()).ownerId(),
               "Run from an owned temporary provider test directory.");
        ensure(QDir::setCurrent(path), "Cannot access the owned test folder.");
        const auto prefs = QDir::current().filePath("isolated.ini");
        if (step == "preflight")
            savedSettings(prefs);
        ensure(QFileInfo::exists(prefs), "Check saved connections first.");
        auto runtime = std::make_shared<Runtime>();
        Studio studio({{}, path + "/Movies", path + "/Cache", prefs, runtime});
        ensure(studio.film()->online(), "Online testing disabled.");
        if (step == "preflight" || step == "one-video-050")
            preflight(*runtime, prefs);
        if (step == "preflight") {
            note("READ_ONLY_OK");
            return 0;
        }
        protect(*runtime, step == "one-video-050");
        if (step == "one-plan-image")
            testImage(studio);
        else if (step == "one-video-050" || step == "inspect-receipt")
            testMovie(studio, step == "inspect-receipt");
        else
            throw std::invalid_argument("Choose an explicit test action.");
        return 0;
    } catch (const std::exception& err) {
        note(QString("CHECK_STOPPED %1").arg(QString::fromUtf8(err.what()).left(260)));
        return 1;
    }
}

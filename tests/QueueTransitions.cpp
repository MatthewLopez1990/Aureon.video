#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "providers/Connections.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QSemaphore>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <atomic>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;

namespace {
struct TestVault final : Vault {
    QSemaphore keys;
    std::atomic_int lookups{0};
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override {
        ++lookups;
        check(keys.tryAcquire(1, 8000), "Test did not release key lookup");
        return "synthetic-key";
    }
};

enum class Scenario { Normal, HeldKeys, Backoff, MissingReceipt, DeclinedImage };

// The two barriers distinguish cancelling before a billable POST from cancelling
// after transmission, while the provider's acknowledgement is still in flight.
struct ProjectQueue {
    QTemporaryDir dir;
    const Scenario scenario;
    std::shared_ptr<TestVault> vault = std::make_shared<TestVault>();
    QSemaphore receipts;
    std::atomic_bool declined{false};
    std::atomic_int uploads{0}, posts{0}, cancellations{0}, polls{0}, downloads{0};
    QByteArray image;
    Studio studio;
    Film& film;

    explicit ProjectQueue(Scenario mode = Scenario::Normal)
        : scenario(mode), studio({{},
                                  dir.filePath("movies"),
                                  dir.filePath("cache"),
                                  dir.filePath("settings.ini"),
                                  testRuntime()}),
          film(*studio.film()) {
        check(dir.isValid(), "Temporary project");
        QBuffer buffer(&image);
        QImage frame(64, 48, QImage::Format_RGB32);
        frame.fill(Qt::blue);
        check(buffer.open(QIODevice::WriteOnly) && frame.save(&buffer, "PNG"), "Test frame");
        if (mode != Scenario::HeldKeys)
            vault->keys.release(100);
        studio.createProject("Queue", studio.home());
        saved();
        film.saveConnection("fal", "Simulation", {}, "synthetic-key");
        saved();
        film.setOnline(true);
        film.setBudget(1);
    }

    std::shared_ptr<Runtime> testRuntime() {
        return std::make_shared<Runtime>(
            Runtime{.wire = [this](const Packet& packet,
                                   const media::Work& work) { return reply(packet, work); },
                    .vault = vault,
                    .clients = {}});
    }

    Reply submit(const QByteArray& body, const media::Work& work) {
        const int ticket = ++posts;
        if (scenario == Scenario::DeclinedImage && body.contains("Ada") && !declined.exchange(true))
            return {200, R"({"request_id":"declined"})"};
        for (int i = 0; !receipts.tryAcquire(1, 10); ++i) {
            work.check();
            check(i < 800, "Test did not release provider response");
        }
        if (scenario == Scenario::MissingReceipt)
            return {500, {}};
        return {200, QByteArray(R"({"request_id":"image-)") + QByteArray::number(ticket) + R"("})"};
    }

    Reply reply(const Packet& packet, const media::Work& work) {
        if (packet.url.host() == "rest.fal.ai")
            return {
                200,
                R"({"upload_url":"https://v3.fal.media/upload","file_url":"https://v3.fal.media/guide.png"})"};
        if (packet.url.path() == "/upload") {
            ++uploads;
            check(receipts.tryAcquire(1, 8000), "Test did not release reference upload");
            return {200, "{}"};
        }
        if (packet.method == "POST")
            return submit(packet.body, work);
        if (packet.method == "PUT") {
            ++cancellations;
            return {200, R"({"status":"OK"})"};
        }
        if (packet.url.host() == "v3.fal.media") {
            ++downloads;
            return {200, image};
        }
        const auto path = packet.url.path();
        if (path.endsWith("/status")) {
            ++polls;
            if (scenario == Scenario::Backoff)
                return {429, {}, 120};
            if (path.contains("/mistyped/"))
                return {404, {}};
            if (path.contains("/declined/"))
                return {200, R"({"status":"FAILED"})"};
            return {200, R"({"status":"COMPLETED"})"};
        }
        return {200, R"({"images":[{"url":"https://v3.fal.media/frame.png"}]})"};
    }

    void saved() {
        check(QTest::qWaitFor([&] { return !studio.busy(); }, 5000), "Project save");
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    void idle() {
        check(QTest::qWaitFor([&] { return !studio.busy() && !film.working(); }, 6000),
              "All work should finish or pause promptly");
    }
    void character() { film.createReference("Character", "River", "Blue coat", "fal.flux"); }
    int count(const QString& field) const {
        return std::ranges::count_if(film.jobs(),
                                     [&](const QVariant& row) { return row.toMap()[field].toBool(); });
    }
};

template <class Revoke> void revokeBeforeSend(Revoke revoke) {
    ProjectQueue q(Scenario::HeldKeys);
    q.character();
    check(QTest::qWaitFor([&] { return q.vault->lookups == 3 && !q.studio.busy(); }, 4000),
          "All three requests reached key lookup");
    check(q.posts == 0 && q.count("active") == 3, "No transmission before key retrieval");
    revoke(q.film);
    q.saved();
    q.receipts.release(3);
    q.vault->keys.release(30);
    q.idle();
    check(q.posts == 0 && q.cancellations == 0 && q.count("cancelled") == 3 &&
              q.film.spending()["reserved"] == "$0.00",
          "Revoked requests release their reservations without contacting the provider");
}

void stopDuringUpload() {
    ProjectQueue q;
    q.film.createReference("Prop", "Lantern", "Glass and brass", "local.study");
    q.idle();
    check(q.film.resolve("@Lantern.main")["refs"].toList().size() == 1,
          "An approved reference is available");
    q.film.createShotVideo({}, "Pendulum", "@Lantern.main sways gently in the breeze.", 5,
                           "fal.animate");
    check(QTest::qWaitFor([&] { return q.uploads == 1 && !q.studio.busy(); }, 4000),
          "Upload reached storage");
    q.film.stopBatch();
    q.saved();
    q.receipts.release(2);
    q.idle();
    check(!q.posts && !q.cancellations && q.count("cancelled") == 1 &&
              q.film.spending()["reserved"] == "$0.00",
          "Stopping during reference upload prevents the subsequent video purchase");
}

void renderDuringSubmission() {
    ProjectQueue q;
    q.film.createShotVideo({}, "Flight", "A flock passes the lighthouse.", 4, "fal.muse2");
    check(QTest::qWaitFor([&] { return q.posts == 1 && !q.studio.busy(); }, 4000),
          "Hold a provider request before its receipt");
    check(!q.film.videoSlotBusy("local.canvas") && q.film.videoSlotBusy("fal.muse2"),
          "The local renderer is available while video models are occupied");
    q.film.createShotVideo({}, "Sky", "A luminous planet in orbit", 4, "local.canvas");
    q.saved();
    const auto concurrent =
        QTest::qWaitFor([&] { return q.film.batch()["activeVideos"] == 2 && !q.studio.busy(); }, 2500);
    const auto held = q.film.spending()["reserved"];
    const auto bothBusy = q.film.videoSlotBusy("fal.muse2") && q.film.videoSlotBusy("local.canvas");
    q.film.stopBatch();
    q.saved();
    q.receipts.release(2);
    q.idle();
    check(concurrent && bothBusy, "Motion Studio renders locally while a provider is busy");
    check(q.posts == 1 && held == "$0.32" && !q.film.videoWorking(),
          "Only the provider reserves money and both workers stop");
}

void startTwoCharacters(ProjectQueue& q) {
    for (const auto& name : {"Ada", "Belle"}) {
        q.film.addAsset("Character", name, "Blue coat");
        q.saved();
    }
    q.film.generateAllImages("fal.flux");
    check(QTest::qWaitFor([&] { return q.posts == 5 && !q.studio.busy(); }, 4000),
          "Five requests are already in flight");
    check(q.film.assets().size() == 2, "Both characters have been saved");
}

void cancelOnlyFront() {
    ProjectQueue q;
    startTwoCharacters(q);
    const auto jobs = q.film.jobs();
    const auto ada = q.film.assets().first().toMap()["id"];
    const auto front = std::ranges::find_if(jobs, [&](const QVariant& value) {
        const auto job = value.toMap();
        return job["asset"] == ada && job["view"] == "Front" && job["active"].toBool();
    });
    check(front != jobs.end() && q.count("waiting") == 1, "One unrelated view is waiting");
    q.film.cancelJob(front->toMap()["id"].toString());
    q.saved();
    q.receipts.release(6);
    q.idle();
    check(q.posts == 6 && q.cancellations == 1 && q.downloads == 5 && q.count("cancelled") == 1,
          "Only the selected view is cancelled, including when its receipt arrives later");
    const auto assets = q.film.assets();
    check(assets.size() == 2 && assets.first().toMap()["approved"] == 2 &&
              assets.last().toMap()["approved"] == 3,
          "Cancelling Ada's front view preserves all of Belle's views");
}

void declinedImage() {
    ProjectQueue q(Scenario::DeclinedImage);
    startTwoCharacters(q);
    // Hold all successes until Ada's rejection is saved. Their order must not decide
    // whether Belle's last waiting view is generated.
    check(QTest::qWaitFor([&] { return q.count("failed") == 1 && !q.studio.busy(); }, 6000),
          "Provider declined a submitted image");
    q.receipts.release(6);
    q.idle();
    const auto assets = q.film.assets();
    check(q.posts == 6 && q.downloads == 5 && !q.count("cancelled") && assets.size() == 2 &&
              assets.first().toMap()["approved"] == 2 && assets.last().toMap()["approved"] == 3,
          "One confirmed image failure preserves the other character's waiting references");
    const auto jobs = q.film.jobs();
    const auto declined = std::ranges::find_if(
        jobs, [](const QVariant& row) { return row.toMap()["remote"] == "declined"; });
    check(declined != jobs.end() && declined->toMap()["failed"].toBool() &&
              declined->toMap()["canSettle"].toBool(),
          "A failed job with a receipt can record a confirmed charge");
    q.film.confirmCharge(declined->toMap()["id"].toString(), .01);
    q.saved();
    const auto project = q.studio.folder();
    q.studio.closeProject();
    q.saved();
    q.studio.openProject(project);
    q.saved();
    check(q.film.spending()["settled"] == "$0.01" && q.film.spending()["reserved"] == "$0.03" &&
              q.posts == 6,
          "A confirmed failed charge survives restart without double counting");
}

void interruptedBatch() {
    ProjectQueue q;
    q.character();
    check(QTest::qWaitFor([&] { return q.posts == 3 && !q.studio.busy(); }, 4000),
          "Three independent submissions");
    q.receipts.release(1);
    check(QTest::qWaitFor(
              [&] {
                  return !q.studio.busy() && std::ranges::any_of(q.film.jobs(), [](const QVariant& row) {
                      return !row.toMap()["remote"].toString().isEmpty();
                  });
              },
              4000),
          "First receipt saved");
    auto project = q.studio.folder();
    q.studio.closeProject();
    q.saved();
    q.receipts.release(2);
    q.studio.createProject("Another project", q.studio.home());
    q.saved();
    q.film.storeScript("New story");
    q.saved();
    check(q.film.jobs().isEmpty() && q.film.script() == "New story",
          "No callbacks cross into another project");
    q.studio.closeProject();
    q.saved();
    q.studio.openProject(project);
    q.saved();
    check(q.count("canResume") == 1 && q.count("uncertain") == 2 && q.posts == 3 && !q.polls &&
              q.film.spending()["reserved"] == "$0.018",
          "Restart preserves known and uncertain receipts with no automatic network activity");
    const auto pending = q.film.jobs();
    for (const auto& row : pending) {
        const auto job = row.toMap();
        const auto id = job["id"].toString();
        if (job["canResume"].toBool())
            q.film.resumeJob(id);
        else
            q.film.checkReceipt(id, "recovered-" + job["view"].toString());
        q.idle();
    }
    check(q.posts == 3 && q.downloads == 3 && q.film.jobs().size() == 3 &&
              std::ranges::all_of(q.film.jobs(),
                                  [](const QVariant& row) { return row.toMap()["status"] == "Ready"; }),
          "Recover all three images without repeating a submission");
    const auto assets = q.film.assets();
    check(assets.size() == 1 && assets.first().toMap()["approved"] == 3,
          "All recovered views retain the original batch's automatic approval");
}

void offlineDuringBackoff() {
    ProjectQueue q(Scenario::Backoff);
    q.receipts.release(3);
    q.character();
    check(QTest::qWaitFor([&] { return q.polls == 3 && !q.studio.busy(); }, 6000),
          "Three status checks received Retry-After");
    q.film.setOnline(false);
    q.idle();
    check(q.count("canResume") == 3 && !q.count("active") && q.posts == 3 && q.polls == 3 &&
              q.film.spending()["reserved"] == "$0.018",
          "Offline frees all lanes during a long retry delay and preserves receipts and reservations");
}

void pausedTake() {
    ProjectQueue q;
    q.film.setBudget(5);
    q.film.storeShot({}, "Out of the Den", "A fox steps outside.", 7);
    q.saved();
    q.film.storeShot({}, "Trail", "Paw prints.", 7);
    q.saved();
    q.receipts.release(1);
    q.film.generateVideos("fal.muse2", {}, {}, false);
    q.idle();
    const auto shot = q.film.shots().first().toMap()["id"].toString();
    const auto history = q.film.jobs();
    const auto job =
        std::ranges::find_if(history, [&](const QVariant& v) { return v.toMap()["shot"] == shot; });
    check(job != history.end() && job->toMap()["blocked"].toBool() && job->toMap()["canResume"].toBool(),
          "An interrupted result stays visible and resumable");
    q.film.generateVideos("fal.muse2", {}, {}, false);
    check(q.posts == 1 && q.studio.error().contains("Out of the Den") &&
              q.studio.error().contains("Muse Video 2") && q.studio.error().contains("Resume") &&
              q.studio.error().contains("Paused"),
          "A paused receipt explains what blocked the batch and how to recover without resubmission");
    q.studio.clearError();
    q.film.resumeVideoReceipt("wrong-receipt");
    check(!q.studio.error().isEmpty() && q.posts == 1, "No automatic retry of an unknown receipt");
    q.studio.clearError();
    q.film.resumeVideoReceipt(job->toMap()["remote"].toString());
    q.idle();
    check(q.posts == 1 && q.polls >= 2, "Resume never purchases another take");
}
void correctReceipt() {
    ProjectQueue q(Scenario::MissingReceipt);
    q.receipts.release(1);
    q.film.createReference("Style", "Mist", "Low contrast", "fal.flux");
    q.idle();
    check(q.count("uncertain") == 1 && q.posts == 1, "Provider did not return a receipt");
    const auto id = q.film.jobs().first().toMap()["id"].toString();
    q.film.checkReceipt(id, "mistyped");
    q.idle();
    check(q.polls == 1 && q.count("uncertain") == 1 && q.film.spending()["reserved"] == "$0.006",
          "A rejected manual ID leaves the Request ID action available and keeps the original "
          "reservation");
    q.studio.clearError();
    q.film.checkReceipt(id, "corrected");
    q.idle();
    const auto job = q.film.jobs().first().toMap();
    check(q.posts == 1 && q.downloads == 1 && job["remote"] == "corrected" && job["status"] == "Ready",
          "A corrected ID retrieves the result without purchasing another image");
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    return runTests([] {
        revokeBeforeSend([](Film& film) { film.stopBatch(); });
        revokeBeforeSend([](Film& film) { film.setOnline(false); });
        revokeBeforeSend([](Film& film) { film.setBudget(0); });
        stopDuringUpload();
        renderDuringSubmission();
        cancelOnlyFront();
        declinedImage();
        interruptedBatch();
        offlineDuringBackoff();
        pausedTake();
        correctReceipt();
    });
}

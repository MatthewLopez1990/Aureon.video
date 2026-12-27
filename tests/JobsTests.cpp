#include "Checks.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/Portable.hpp"
#include "media/Sound.hpp"
#include "providers/Jobs.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <cmath>
#include <numbers>
using namespace aureon;
using namespace aureon::providers;
using namespace aureon::creative;
namespace {
void exercise(QString root) {
    auto project = Project::create(root + "/shots.aureon", "Short");
    auto book = Book::open(*project);
    book.script("Morning light on a wooded trail.");
    auto shot = book.saveShot({}, "Morning", "The light moves across the path.", 3);
    book.store(*project);
    auto queue = Jobs::open(*project);
    Request request = motion(book.shot(shot), "local.story", 1);
    auto seal = digest(request);
    auto different = request;
    different.prompt = "Different";
    rejects([&] { queue.approve(different, seal, 0); }, "review");
    auto job = queue.approve(request, seal, 0);
    check(queue.entries.size() == 1 && queue.at(job).phase == Phase::Approved,
          "One approval, one attempt");
    queue.begin(job);
    queue.store(*project);
    auto resumed = Jobs::open(*project);
    check(resumed.at(job).phase == Phase::Paused, "Interrupted local render can be resumed");
    resumed.resume(job);
    resumed.begin(job);
    resumed.store(*project);
    const media::Engine engine(root + "/proxy");
    Workload jobInput{project->folder(), resumed.at(job)};
    auto completed = localResult(jobInput, engine, {});
    check(completed.take && QFileInfo::exists(takePath(project->folder(), completed.take->digest,
                                                       completed.take->suffix)),
          "Local animatic saved in Takes");
    book.saveShot(shot, "Morning", "Lights dim.", 3);
    book.store(*project);
    check(finish(*project, resumed, book, job, completed), "Verified take attached");
    check(!finish(*project, resumed, book, job, completed), "Duplicate cannot attach");
    check(book.takes.size() == 1 && book.takes.first().late && project->read().sequence.clips.empty(),
          "Late take goes to review only");
    check(Jobs::open(*project).at(job).phase == Phase::Ready && Book::open(*project).takes.size() == 1,
          "Atomic job result persists");
    auto queued = resumed.approve(request, seal, 0);
    resumed.begin(queued);
    resumed.requestCancel(queued);
    auto late = completed;
    late.take->id = fresh();
    late.take->operation = queued;
    check(finish(*project, resumed, book, queued, late) && book.takes.last().cancelled,
          "Result arriving after cancellation is labeled");
    auto stop = resumed.approve(request, seal, 0);
    resumed.requestCancel(stop);
    check(resumed.at(stop).phase == Phase::Cancelled, "Cancel before submit");
    auto stored = book.takes.first();
    auto asset = materialize(project->folder(), stored, engine, {});
    project->registerFile(asset.file);
    project->registerFile(asset.file);
    check(project->read().library.size() == 1 && !project->read().media,
          "Keep is idempotent and separate from Insert");
    auto remote = motion(book.shot(shot), "fal.kling", 7);
    remote.account = "Director";
    remote.binding = QString(64, 'f');
    const auto price = quote(remote);
    check(price > 0, "Remote requests have an estimate");
    rejects([&] { resumed.approve(remote, digest(remote), price - 1); }, "limit");
    auto live = resumed.approve(remote, digest(remote), price);
    resumed.begin(live);
    resumed.store(*project);
    auto recovered = Jobs::open(*project);
    check(recovered.at(live).phase == Phase::Uncertain && recovered.exposure().reserved == price,
          "Ambiguous submission stays reserved");
    rejects([&] { recovered.resume(live); }, "provider");
    rejects([&] { recovered.approve(remote, digest(remote), price); }, "limit");
    recovered.reconcile(live, "receipt-123");
    recovered.running(live);
    recovered.store(*project);
    recovered = Jobs::open(*project);
    check(recovered.at(live).remote == "receipt-123" && recovered.at(live).phase == Phase::Running,
          "Resume only known request IDs");
    recovered.requestCancel(live);
    check(recovered.at(live).phase == Phase::CancelRequested, "Remote cancel awaits confirmation");
    recovered.cancelled(live);
    check(recovered.exposure().reserved == 0, "Confirmed cancellation releases reservation");
    auto unknown = remote;
    unknown.route = "higgs.wan";
    rejects([&] { recovered.approve(unknown, digest(unknown), 10000000); }, "unknown");
    auto sound = audio("Wind", "Rainy gust", 2, "local.sound", 44);
    auto op = recovered.approve(sound, digest(sound), 0);
    recovered.begin(op);
    recovered.store(*project);
    auto cue = localResult({project->folder(), recovered.at(op)}, engine, {});
    check(cue.take->sound && finish(*project, recovered, book, op, cue),
          "Generated sound is its own take");
    check(project->read().sequence.clips.empty(), "No automatic insert");
    Request image;
    image.route = "chatgpt.image";
    image.account = "ChatGPT";
    image.binding = QString(64, 'e');
    image.prompt = "Snow at dawn";
    auto task = recovered.approve(image, digest(image), 0);
    recovered.begin(task);
    recovered.running(task);
    recovered.store(*project);
    auto afterRestart = Jobs::open(*project);
    check(afterRestart.at(task).phase == Phase::Failed &&
              afterRestart.at(task).note.contains("Interrupted") &&
              afterRestart.exposure().reserved == 0,
          "A subscription image never resubmits after interruption");
    rejects([&] { afterRestart.resume(task); }, "provider");
    rejects([&] { afterRestart.settle(task, 4000); }, "API");
    const auto persisted = project->document("operations").body;
    check(persisted.find("https:") == std::string::npos &&
              persisted.find("Authorization") == std::string::npos,
          "No credential or expiring locator in job data");
}
void covers(const QString& root) {
    auto project = Project::create(root + "/covers.aureon", "Covers");
    auto queue = Jobs::open(*project);
    auto book = Book::open(*project);
    check(!book.encode().contains("covers"), "A project without thumbnails is saved as before");
    media::Engine engine(root + "/cache");
    Request cover;
    cover.route = "local.study";
    cover.view = coverView;
    cover.style = "Set";
    cover.title = "Thumbnail";
    cover.prompt = "A bold thumbnail";
    // Several variations are ordered together. They are not repeats of each other.
    cover.seed = 1;
    auto other = cover;
    other.seed = 2;
    const auto ids = queue.approveBatch({cover, other}, 0);
    for (const auto& id : ids) {
        queue.begin(id);
        queue.running(id);
        const auto result = localResult({project->folder(), queue.at(id)}, engine, {});
        check(!result.image.isEmpty() && finish(*project, queue, book, id, result), "Keep a thumbnail");
    }
    const auto saved = Book::open(*project);
    check(saved.covers.size() == 2 && saved.covers.first().id == ids.first() &&
              saved.covers.first().prompt == cover.prompt && saved.assets.isEmpty() &&
              QFileInfo::exists(referencePath(project->folder(), saved.covers.last().digest)),
          "Thumbnails stay with the project, apart from its references");
    auto damaged = saved;
    damaged.covers.first().digest = "nope";
    rejects([&] { damaged.encode(); }, "thumbnail");
    project->save();
    creative::collectProject(*project, root + "/Copy.aureon", {});
    const auto copy = Project::open(root + "/Copy.aureon");
    check(QFileInfo::exists(referencePath(copy->folder(), saved.covers.last().digest)),
          "A portable copy brings the thumbnails");
}
void longHistory(const QString& root) {
    auto project = Project::create(root + "/busy.aureon", "Busy");
    auto queue = Jobs::open(*project);
    Request image;
    image.route = "chatgpt.image";
    image.account = "ChatGPT";
    image.binding = QString(64, 'e');
    QString last;
    for (int i = 0; i < 1400; ++i) {
        image.prompt = QString::number(i) + QString(3400, 'p');
        last = queue.approve(image, digest(image), 0);
        if (i < 1399)
            queue.fail(last, "Declined");
    }
    queue.store(*project);
    const auto saved = Jobs::open(*project, false);
    check(saved.entries.size() == 1400 && saved.at(last).request.prompt == image.prompt,
          "A long job history keeps every record and all of its recent requests");
    check(saved.entries.first().request.prompt.startsWith("0pp"),
          "Older requests keep their opening words");
}
void autoLevelAccept(const QString& root) {
    auto project = Project::create(root + "/level.aureon", "Level");
    auto queue = Jobs::open(*project);
    auto sound = audio("QuietCue", "Soft wind", 2, "local.sound", 7);
    const auto id = queue.approve(sound, digest(sound), 0);
    queue.begin(id);
    queue.store(*project);

    const QString rawWav = root + "/quiet_cue.wav";
    QByteArray pcm(sampleRate * 2 * 4, 0);
    for (Sample i = 0; i < sampleRate * 2; ++i) {
        const double s = 1200.0 * std::sin(2.0 * std::numbers::pi * 440.0 * i / sampleRate);
        const auto q = qint16(std::lround(s));
        qToLittleEndian(q, pcm.data() + i * 4);
        qToLittleEndian(q, pcm.data() + i * 4 + 2);
    }
    QFile f(rawWav);
    check(f.open(QIODevice::WriteOnly), "Write quiet cue WAV");
    auto le32 = [&](quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        f.write(b, 4);
    };
    auto le16 = [&](quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        f.write(b, 2);
    };
    const quint32 dataBytes = quint32(pcm.size());
    f.write("RIFF", 4);
    le32(36 + dataBytes);
    f.write("WAVEfmt ", 8);
    le32(16);
    le16(1);
    le16(2);
    le32(sampleRate);
    le32(sampleRate * 4);
    le16(4);
    le16(16);
    f.write("data", 4);
    le32(dataBytes);
    f.write(pcm);
    f.close();

    const media::Engine engine(root + "/level_cache");
    Workload rawInput{project->folder(), queue.at(id), {}, false};
    const auto rawRes = acceptOutput(rawInput, engine, rawWav, {});
    const auto rawAsset = materialize(project->folder(), *rawRes.take, engine, {});
    const double rawLufs =
        media::integratedLoudness(rawAsset.preview->pcm, 0, rawAsset.preview->pcm.size() / 4);

    auto sound2 = audio("LeveledCue", "Soft wind leveled", 2, "local.sound", 8);
    const auto id2 = queue.approve(sound2, digest(sound2), 0);
    queue.begin(id2);
    Workload normInput{project->folder(), queue.at(id2), {}, true};
    const auto normRes = acceptOutput(normInput, engine, rawWav, {});
    const auto normAsset = materialize(project->folder(), *normRes.take, engine, {});
    const double normLufs =
        media::integratedLoudness(normAsset.preview->pcm, 0, normAsset.preview->pcm.size() / 4);
    check(rawLufs < -25.0 && normLufs > rawLufs + 6.0 && std::abs(normLufs - (-16.0)) <= 2.5,
          "acceptOutput auto-levels generated audio when enabled and preserves raw when disabled");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        QTemporaryDir temp;
        check(temp.isValid(), "Test folder");
        exercise(temp.path());
        covers(temp.path());
        longHistory(temp.path());
        autoLevelAccept(temp.path());
    });
}

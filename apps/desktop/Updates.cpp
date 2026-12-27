#include "Updates.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QStorageInfo>
#include <QTimer>

namespace aureon::desktop {
namespace {
const QString repo = "MatthewLopez1990/Aureon.video";
const QString endpoint = "repos/" + repo + "/releases/latest";

constexpr int hours = 6;
#ifdef Q_OS_MACOS
void download(const Release& release, const QString& folder, const media::Work& work) {
    media::ensure(QStorageInfo(folder).bytesAvailable() > release.bytes * 6 + 500'000'000,
                  "There is not enough free disk space for the update.");
    fetchRelease(QUrl("https://github.com/" + repo + "/releases/download/v" + release.version + "/" +
                      release.file),
                 folder + "/" + release.file, release.bytes, work);
}
UpdateResult getRelease(const Release& release, const media::Work& work) {
    const auto update = SelfUpdate::forThisApp();
    if (!update || !update->supported())
        return {UpdateResult::Manual, {}};
    const auto claim = update->claim();
    if (!claim)
        return {UpdateResult::Failed, "Another window is already getting this update."};
    const auto speed = fullSpeed("Getting a new version");
    update->clean();
    if (update->readyVersion() == release.version)
        return {UpdateResult::Ready, release.version};
    media::ensure(QDir().mkpath(update->downloads()), "The update has nowhere to wait.");
    download(release, update->downloads(), work);
    update->prepare(update->downloads() + "/" + release.file, release, work);
    update->clean();
    return {UpdateResult::Ready, release.version};
}
#else
UpdateResult getRelease(const Release&, const media::Work&) {
    return {UpdateResult::Manual, {}};
}
#endif
void lookupRelease(QObject* owner, UpdateSteps::Reply reply) {
    auto* client = new QNetworkAccessManager(owner);
    QNetworkRequest request{QUrl("https://api.github.com/" + endpoint)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(12000);
    request.setRawHeader("User-Agent", "Aureon-video-updates");
    auto* response = client->get(request);
    QObject::connect(response, &QNetworkReply::finished, owner, [client, response, reply] {
        const bool good = response->error() == QNetworkReply::NoError &&
                          response->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const auto json = good ? response->readAll() : QByteArray();
        client->deleteLater();
        reply(json);
    });
}
} // namespace

#ifdef Q_OS_MACOS
void fetchRelease(const QUrl& from, const QString& path, qint64 bytes, const media::Work& work) {
    QProcess process;
    process.setProgram("/usr/bin/curl");
    // -q leaves personal curl settings out of it. Files are for tests; GitHub and its redirects need
    // HTTPS.
    process.setArguments({"-q", "--fail", "--silent", "--location", "--proto", "=https,file",
                          "--proto-redir", "=https", "--connect-timeout", "30", "--output", path,
                          "--url", from.toString(QUrl::FullyEncoded)});
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start();
    // Slow connections take as long as they need. A download that stops growing for two minutes has
    // failed.
    qint64 seen = -1;
    int still = 0;
    while (!process.waitForFinished(250)) {
        const auto now = QFileInfo(path).size();
        still = now == seen ? still + 1 : 0;
        seen = now;
        if (work.progress)
            work.progress(int(std::min<qint64>(90, now * 90 / bytes)));
        if (process.state() == QProcess::NotRunning || work.cancelled->load() || still > 480) {
            process.kill();
            process.waitForFinished(2000);
            work.check();
            media::ensure(false, "The download stopped. It will be tried again later.");
        }
    }
    media::ensure(process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
                  "The download stopped. It will be tried again later.");
}
#endif

Updates::Updates(UpdateSteps custom, QObject* parent) : QObject(parent), steps(std::move(custom)) {
    if (!steps.lookup)
        steps = systemUpdateSteps(this);
    worker.setMaxThreadCount(1);
    clock.setSingleShot(true);
    connect(&clock, &QTimer::timeout, this, [this] {
        check();
        clock.start(hours * 3600 * 1000);
    });
}
Updates::~Updates() {
    work.cancel();
    worker.waitForDone();
}
QString Updates::currentVersion() const {
    return QCoreApplication::applicationVersion();
}
QUrl Updates::releaseUrl() const {
    return QUrl("https://github.com/" + repo + "/releases/latest");
}
void Updates::openRelease() {
    QDesktopServices::openUrl(releaseUrl());
}
void Updates::begin(int firstMilliseconds) {
    begun = true;
    clock.setInterval(firstMilliseconds);
    if (hourly)
        clock.start();
}
void Updates::setAutomatic(bool on) {
    if (hourly == on)
        return;
    hourly = on;
    if (!on)
        clock.stop();
    else if (begun)
        clock.start();
    emit changed();
}
void Updates::show(Stage next) {
    stage = next;
    emit changed();
}
QString Updates::message() const {
    const auto version = "Version " + latest.version;
    switch (stage) {
    case Stage::Idle:
        return {};
    case Stage::Checking:
        return "Checking the latest release on GitHub…";
    case Stage::Current:
        return "Aureon.video is up to date.";
    case Stage::Unknown:
        return "Couldn’t check for a new version. Try again later or open the GitHub release page.";
    case Stage::Manual:
        return version + " is available. Download it from the GitHub release page.";
    case Stage::Getting:
        return percent < 90 ? QString("Getting version %1 in the background · %2%")
                                  .arg(latest.version)
                                  .arg(percent)
                            : "Checking version " + latest.version + "…";
    case Stage::Ready:
        return version + " is ready. It installs itself when you quit.";
    case Stage::Failed:
        return version + " is available but was not installed. " + issue;
    }
    return {};
}
void Updates::check() {
    if (running())
        return;
    const auto token = ++attempt;
    latest = {};
    show(Stage::Checking);
    steps.lookup([self = QPointer<Updates>(this), token](const QByteArray& json) {
        if (self && self->stage == Stage::Checking && token == self->attempt)
            self->received(json);
    });
}
void Updates::received(const QByteArray& json) {
    latest = readRelease(json);
    if (latest.version.isEmpty())
        show(Stage::Unknown);
    else if (!available())
        show(Stage::Current);
    else if (!latest.downloadable())
        show(Stage::Manual);
    else
        get();
}
void Updates::get() {
    percent = 0;
    work = {};
    work.progress = [this](int value) {
        QMetaObject::invokeMethod(this, [this, value] {
            if (stage == Stage::Getting && percent != value) {
                percent = value;
                emit changed();
            }
        });
    };
    show(Stage::Getting);
    worker.start([this, work = work, release = latest] {
        UpdateResult result;
        try {
            result = steps.get(release, work);
        } catch (const std::exception& e) {
            result = {UpdateResult::Failed, QString::fromUtf8(e.what())};
        }
        QMetaObject::invokeMethod(this, [this, result] { finished(result); });
    });
}
void Updates::finished(const UpdateResult& result) {
    issue = result.detail;
    show(result.kind == UpdateResult::Ready    ? Stage::Ready
         : result.kind == UpdateResult::Manual ? Stage::Manual
                                               : Stage::Failed);
    if (result.kind == UpdateResult::Ready && waiting != result.detail) {
        waiting = result.detail;
        emit changed();
        emit prepared(waiting);
    }
}
UpdateSteps systemUpdateSteps(QObject* owner) {
    return {[owner](UpdateSteps::Reply reply) { lookupRelease(owner, std::move(reply)); }, getRelease};
}
} // namespace aureon::desktop

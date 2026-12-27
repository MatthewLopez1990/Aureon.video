#include "Checks.hpp"
#include "apps/desktop/Updates.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
using namespace aureon;
using namespace aureon::desktop;
namespace {
QByteArray release(const QByteArray& version, bool download = true) {
    return R"({"tag_name":"v)" + version + R"(","draft":false,"prerelease":false,"assets":[)" +
           (download ? R"({"name":"Aureon.video-)" + version +
                           R"(-macOS-universal.dmg","size":9,"digest":"sha256:)" + QByteArray(64, 'a') +
                           R"("})"
                     : QByteArray()) +
           "]}";
}
void looking() {
    int calls = 0;
    Updates::Reply reply;
    UpdateSteps steps;
    steps.lookup = [&](Updates::Reply done) {
        ++calls;
        reply = std::move(done);
    };
    steps.get = [](const Release&, const media::Work&) {
        return UpdateResult{UpdateResult::Manual, {}};
    };
    Updates service(steps);
    check(!service.running() && !calls && !service.available(), "Nothing happens until it is started");
    service.check();
    service.check();
    check(calls == 1 && service.running(), "One lookup at a time");
    reply(release("0.10.2", false));
    check(!service.running() && service.available() && !service.ready() &&
              service.latestVersion() == "0.10.2" && service.message().contains("GitHub"),
          "Without a checked download, point to the release page");
    auto old = reply;
    service.check();
    old(release("2.0.0"));
    check(service.running() && !service.available(), "Ignore stale replies");
    reply(release("0.9.0"));
    check(!service.available() && service.message().contains("up to date"), "Current version");
    service.check();
    reply({});
    check(service.message().contains("GitHub") && !service.running(),
          "A failed check points to the release page");
    check(!service.message().contains("private") && !service.message().contains("sign in"),
          "Releases are public and need no account");
    service.check();
    reply(release("1.0.0"));
    check(QTest::qWaitFor([&] { return !service.running(); }) && service.available() &&
              !service.ready() && service.message().contains("release page"),
          "A copy that cannot replace itself points to the release page");
    check(service.releaseUrl().toString() ==
              "https://github.com/MatthewLopez1990/Aureon.video/releases/latest",
          "Always open the trusted repository");
}
void getting() {
    std::atomic_int calls = 0, downloads = 0;
    std::atomic_bool go = false;
    QString issue;
    QByteArray latest = release("1.0.0");
    UpdateSteps steps;
    steps.lookup = [&](Updates::Reply done) {
        ++calls;
        done(latest);
    };
    steps.get = [&](const Release& next, const media::Work& work) {
        ++downloads;
        work.progress(40);
        while (!go) {
            work.check();
            QThread::msleep(2);
        }
        return issue.isEmpty() ? UpdateResult{UpdateResult::Ready, next.version}
                               : UpdateResult{UpdateResult::Failed, issue};
    };
    Updates service(steps);
    QSignalSpy prepared(&service, &Updates::prepared);
    service.setAutomatic(false);
    service.begin(1);
    QTest::qWait(40);
    check(!calls, "Automatic updates can be turned off");
    service.setAutomatic(true);
    check(QTest::qWaitFor([&] { return service.progress() == 40; }) && calls == 1 && service.running(),
          "Find and get a new version without a click");
    service.check();
    check(calls == 1 && service.message().contains("1.0.0") && service.message().contains("40%"),
          "Asking again shows the work already underway");
    go = true;
    check(QTest::qWaitFor([&] { return service.ready(); }) && prepared.size() == 1 &&
              !service.running() && service.message().contains("quit"),
          "It is ready and waits for a good moment");
    service.check();
    check(QTest::qWaitFor([&] { return !service.running(); }) && prepared.size() == 1,
          "Announce each version once");
    check(!service.restarting(), "Never restarts by itself");
    issue = "Not signed.";
    latest = release("1.1.0");
    service.check();
    check(QTest::qWaitFor([&] { return !service.running(); }) && service.available() &&
              service.message().contains("Not signed.") && service.property("readyVersion") == "1.0.0",
          "Say why a version was refused, and keep the one that was ready");
    go = false;
    service.check();
    check(QTest::qWaitFor([&] { return downloads == 4; }), "Working when the app closes");
}
#ifdef Q_OS_MACOS
void fetching() {
    const QTemporaryDir folder;
    const auto source = folder.filePath("source.dmg"), copy = folder.filePath("copy.dmg");
    const QByteArray bytes(300'000, 'u');
    QFile file(source);
    check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Fixture");
    file.close();
    // A Mac fresh from the box has no developer tools on its path.
    qputenv("PATH", "/nowhere");
    fetchRelease(QUrl::fromLocalFile(source), copy, bytes.size(), {});
    QFile saved(copy);
    check(saved.open(QIODevice::ReadOnly) && saved.readAll() == bytes,
          "Get the file with nothing extra installed");
    const auto get = [&](const QUrl& from, const media::Work& work = {}) {
        return [&, from, work] { fetchRelease(from, copy, bytes.size(), work); };
    };
    rejects(get(QUrl::fromLocalFile(folder.filePath("missing.dmg"))), "download stopped");
    // Refused before connecting. An unprotected address never gets as far as the network.
    rejects(get(QUrl("http://127.0.0.1/update.dmg")), "download stopped");
    media::Work closing;
    closing.cancel();
    rejects(get(QUrl::fromLocalFile("/dev/zero"), closing), "ancel");
}
#endif
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationVersion("0.9.0");
    return runTests([] {
        looking();
        getting();
#ifdef Q_OS_MACOS
        fetching();
#endif
    });
}

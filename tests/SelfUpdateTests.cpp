#include "Checks.hpp"
#include "apps/desktop/SelfUpdate.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
using namespace aureon;
using namespace aureon::desktop;
namespace {
void tool(const QString& program, const QStringList& arguments) {
    check(QProcess::execute(program, arguments) == 0, (program + " prepares the fixture").toStdString());
}
// A tiny signed app whose only program sleeps.
void makeApp(const QString& path, const QString& version, const QString& id = "video.aureon.test") {
    check(QDir().mkpath(path + "/Contents/MacOS") && QFile::copy("/bin/sleep", path + "/Contents/MacOS/Test"),
          "Fixture app");
    QFile plist(path + "/Contents/Info.plist");
    check(plist.open(QIODevice::WriteOnly), "Fixture version");
    plist.write(QString(R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>CFBundleExecutable</key><string>Test</string>
<key>CFBundleIdentifier</key><string>%1</string><key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>%2</string></dict></plist>)")
                    .arg(id, version)
                    .toUtf8());
    plist.close();
    tool("/usr/bin/codesign", {"--force", "--sign", "-", "--identifier", id, path});
}
QString makeImage(const QString& folder, const QString& label, const QString& version) {
    makeApp(folder + "/" + label + "/Test.app", version);
    const auto image = folder + "/" + label + ".dmg";
    tool("/usr/bin/hdiutil", {"create", "-quiet", "-ov", "-volname", label, "-srcfolder",
                              folder + "/" + label, "-format", "UDRO", image});
    return image;
}
Release released(const QString& image, const QString& version) {
    return {version, "Test.dmg", QString::fromStdString(media::hashFile(image, {})), QFileInfo(image).size()};
}
void reading() {
    const QByteArray digest(64, 'a');
    const auto json = [&](const QByteArray& tag, const QByteArray& extra = {}) {
        return R"({"tag_name":")" + tag + R"(","draft":false,"prerelease":false,"assets":[)" +
               R"({"name":"Aureon.video-1.2.0-examples.zip","size":5,"digest":"sha256:)" + digest + R"("},)" +
               R"({"name":"Aureon.video-1.2.0-macOS-universal.dmg","size":7,"digest":"sha256:)" + digest +
               R"("}])" + extra + "}";
    };
    const auto release = readRelease(json("v1.2.0"));
    check(release.version == "1.2.0" && release.downloadable() && release.bytes == 7 &&
              release.sha256 == QString(digest) && release.file.endsWith("universal.dmg"),
          "Find the Mac download and its checksum");
    check(readRelease(json("v1.3.0")).version == "1.3.0" && !readRelease(json("v1.3.0")).downloadable(),
          "Only the file of that version counts");
    check(readRelease(json("v1.2.0-beta")).version.isEmpty() &&
              readRelease(R"({"tag_name":"v1.2.0","draft":true,"prerelease":false})").version.isEmpty() &&
              readRelease(R"({"tag_name":"v1.2.0"})").version.isEmpty() && readRelease("no").version.isEmpty(),
          "Never offer a draft or prerelease");
    check(newerVersion("0.10.0", "0.9.9") && !newerVersion("0.9.9", "0.9.9") && !newerVersion("", "0.9.9") &&
              !newerVersion("0.9.8", "0.9.9"),
          "Versions compare as numbers");
}
struct Fixture {
    QTemporaryDir dir;
    QString root = QDir(dir.path()).canonicalPath();
    QString app = root + "/Applications/Test.app", folder = root + "/Update";
    SelfUpdate update{app, folder, {"=identifier \"video.aureon.test\"", false}};
    Fixture() { makeApp(app, "1.0.0"); }
};
void refusing() {
    Fixture test;
    auto& [dir, root, app, folder, update] = test;
    const SelfUpdate strict(app, root + "/Strict", releasePolicy());
    check(update.supported() && !strict.supported(), "Only a copy signed by its maker updates itself");
    check(update.readyVersion().isEmpty() && !update.install(), "Nothing to install yet");
    const auto image = makeImage(root, "next", "1.1.0");
    const auto good = released(image, "1.1.0");
    auto wrong = good;
    wrong.sha256 = QString(64, 'a');
    rejects([&] { update.prepare(image, wrong); }, "changed on the way");
    wrong = good;
    wrong.version = "1.2.0";
    rejects([&] { update.prepare(image, wrong); }, "different version");
    rejects([&] { update.prepare(image, released(image, "1.0.0")); }, "already installed");
    rejects([&] { strict.prepare(image, good); }, "not signed");
    QFile broken(root + "/broken.dmg");
    check(broken.open(QIODevice::WriteOnly) && broken.write("not a disk") == 10, "Fixture");
    broken.close();
    rejects([&] { update.prepare(broken.fileName(), released(broken.fileName(), "1.1.0")); }, "could not be opened");
    media::Work stopped;
    stopped.cancelled->store(true);
    rejects([&] { update.prepare(image, good, stopped); }, "");
    check(SelfUpdate::versionOf(app) == "1.0.0" && update.readyVersion().isEmpty() &&
              QDir(folder).entryList({"checking-*"}, QDir::Dirs).isEmpty(),
          "A refused update leaves nothing behind");
}
void installing() {
    Fixture test;
    auto& [dir, root, app, folder, update] = test;
    const auto image = makeImage(root, "next", "1.1.0");
    update.prepare(image, released(image, "1.1.0"));
    check(update.readyVersion() == "1.1.0" && SelfUpdate::versionOf(app) == "1.0.0",
          "The new version waits and the open one stays");
    QProcess running;
    running.start(app + "/Contents/MacOS/Test", {"60"});
    check(running.waitForStarted(), "Another copy is open");
    check(!update.install() && SelfUpdate::versionOf(app) == "1.0.0", "Never replace an app that is open");
    running.kill();
    running.waitForFinished();
    check(update.install() && SelfUpdate::versionOf(app) == "1.1.0" && update.supported(),
          "The new version takes its place");
    check(!update.install() && update.readyVersion().isEmpty(), "Once");
    check(SelfUpdate::versionOf(folder + "/ready/Test.app") == "1.0.0", "The earlier version is kept until the new one opens");
    update.clean();
    check(!QFileInfo::exists(folder + "/ready") && !QFileInfo::exists(folder + "/download"), "Then it is cleared");

    check(QDir().mkpath(folder + "/ready"), "Fixture");
    // Something that changed while it waited is thrown away.
    makeApp(folder + "/ready/Test.app", "1.2.0");
    check(update.readyVersion() == "1.2.0", "A version waits");
    QFile program(folder + "/ready/Test.app/Contents/MacOS/Test");
    check(program.open(QIODevice::Append) && program.write("x") == 1, "Fixture");
    program.close();
    check(!update.install() && SelfUpdate::versionOf(app) == "1.1.0" && update.readyVersion().isEmpty(),
          "A changed update is never installed");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const bool install = app.arguments().value(1) == "install";
    return runTests([&] {
        if (install)
            return installing();
        reading();
        refusing();
    });
}

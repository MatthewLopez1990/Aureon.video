#include "Checks.hpp"
#include "creative/Example.hpp"
#include "creative/Portable.hpp"
#include "media/Codec.hpp"
#include "media/Composition.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>

using namespace aureon;
namespace {
QByteArray readFile(const QString& path) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly), "Read test data");
    return f.readAll();
}
void writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "Stage test data");
}
void crashWriter(const QString& folder) {
    auto writer = Project::open(folder);
    const auto view = writer->read();
    writer->dispatch(view.command(Edits{Marker{32, true}}));
    QTextStream(stdout) << "COMMITTED" << Qt::endl;
    QThread::sleep(60);
}
void crashAndRecover(const QString& root) {
    auto source = root + "/First.aureon";
    QProcess writer;
    writer.start(QCoreApplication::applicationFilePath(), {"--write", source});
    check(writer.waitForReadyRead(10000) && writer.readLine().trimmed() == "COMMITTED",
          "Writer produced a committed revision");
    check(Project::open(source)->read().readOnly, "A second process gets read-only access");
    writer.kill();
    check(writer.waitForFinished(10000), "Simulate forced close");
    auto view = Project::open(source)->read();
    check(!view.readOnly && view.sequence.markers.size() == 2, "Reopen after abrupt termination");
    writeFile(source + "/project.sqlite", "damaged test database");
    rejects([&] { Project::open(source); }, "database");
    auto target = root + "/Restored.aureon";
    creative::recoverProject(source, target, {});
    check(!QFileInfo(target).isHidden(), "Recovered project stays visible");
    auto copy = Project::open(target);
    check(copy->read().sequence.markers.size() == 1 && copy->read().sequence.length() == 288,
          "Recover the last explicit backup in another folder");
    check(readFile(source + "/project.sqlite") == "damaged test database",
          "Recovery leaves the original untouched");
    check(creative::Book::open(*copy).takes.size() == 3, "Recover the shot board too");
    rejects([&] { creative::recoverProject(source, target, {}); }, "exists");
}
void portable(const QString& root, const QString& fixtures) {
    const auto first = root + "/First.aureon", collected = root + "/Copy.aureon";
    const auto linked = root + "/Original linked sound.wav";
    check(QFile::copy(fixtures + "/Wind.wav", linked), "Link fixture outside the project");
    media::Engine engine(root + "/cache");
    auto project = Project::create(first, "Before the Rain");
    auto initial = creative::insertExample(*project, engine, fixtures, {});
    auto book = creative::exampleBook(first, initial, fixtures);
    book.store(*project);
    auto file = engine.ingest(first, linked, Origin::Link).file;
    auto view = project->registerFile(file);
    project->save();
    auto moved = root + "/On another disk.aureon";
    writeFile(first + "/device.ini", "device state");
    writeFile(first + "/Assets/unrelated.png", "not a reference");
    media::Work stopped;
    stopped.progress = [&](int) { stopped.cancel(); };
    rejects([&] { creative::collectProject(*project, collected, stopped); }, "cancel");
    check(!QFileInfo::exists(collected), "Cancel leaves no partial project");
    const auto bytes = readFile(linked);
    writeFile(linked, "wrong media");
    rejects([&] { creative::collectProject(*project, collected, {}); }, "changed");
    check(!QFileInfo::exists(collected), "A changed original blocks collection");
    writeFile(linked, bytes);
    auto pin = book.assets.first().versions.first().digest;
    const auto picture = creative::referencePath(first, pin);
    auto png = readFile(picture);
    writeFile(picture, "replaced image");
    rejects([&] { creative::collectProject(*project, collected, {}); }, "changed");
    writeFile(picture, png);
    creative::collectProject(*project, collected, {});
    rejects([&] { creative::collectProject(*project, collected, {}); }, "exists");
    check(project->read().library.at(file.source.id).origin == Origin::Link, "Keep source as linked");
    check(!QFileInfo::exists(collected + "/device.ini") &&
              !QFileInfo::exists(collected + "/Assets/unrelated.png"),
          "No machine state or unrelated files");
    check(!readFile(collected + "/project.sqlite").contains(linked.toUtf8()),
          "Remove old path from database pages");
    project.reset();
    check(QDir().rename(collected, moved) && QFile::rename(linked, linked + ".away") &&
              QDir().rename(first, first + ".away"),
          "Remove the original location and move collected copy");
    auto copy = Project::open(moved);
    auto restored = copy->read();
    const auto& managed = restored.library.at(file.source.id);
    media::Engine clean(root + "/new-cache");
    check(managed.origin == Origin::Copy && clean.open(moved, managed)->frameCount() == 288,
          "A linked bin original opens locally");
    check(restored.id == view.id && restored.sequence.revision == view.sequence.revision &&
              creative::Book::open(*copy).encode() == book.encode(),
          "Preserve history and all approved references");
    check(readFile(creative::referencePath(moved, pin)) == png, "Portable asset version");
    auto receipt =
        clean.renderCut({moved, restored.sequence, restored.library}, root + "/Re-export.mp4");
    check(receipt.frames == 288 && receipt.samples == 576000,
          "Export in a new location with an empty cache");
    check(copy->dispatch(restored.command(Undo{})).sequence.clips.empty(),
          "Retain undo in the new copy");
    check(QFile::rename(linked + ".away", linked) && QDir().rename(first + ".away", first),
          "Restore crash fixture");
    crashAndRecover(root);
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        if (app.arguments().value(1) == "--write")
            return crashWriter(app.arguments().at(2));
        QTemporaryDir dir;
        check(dir.isValid(), "Temporary project location");
        portable(dir.path(), app.arguments().at(1));
    });
}

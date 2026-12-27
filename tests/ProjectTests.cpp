#include "Checks.hpp"
#include "storage/Project.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <sqlite3.h>
using namespace aureon;

namespace {
MediaFile sample(std::string id = "take") {
    return {Source{std::move(id), Rate(), 240, true},
            std::string(64, 'a'),
            "Golden Hour.mov",
            "Media/" + std::string(64, 'a') + ".mov",
            Origin::Sample,
            1280,
            720,
            "{}"};
}

void testSql(const QString& path, const char* query) {
    sqlite3* db = nullptr;
    check(sqlite3_open_v2(path.toUtf8(), &db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK,
          "Open database for test");
    const auto result = sqlite3_exec(db, query, nullptr, nullptr, nullptr);
    sqlite3_close(db);
    check(result == SQLITE_OK, "Fixture SQL");
}

void workflow(const QString& root) {
    const QString path = root + "/First 'film' – 01.aureon";
    auto project = Project::create(path, "First 'film' – 01");
    check(!QFileInfo(path).isHidden(), "New projects must be visible in a file picker");
    auto view = project->read();
    check(view.sequence.clips.empty() && !view.canUndo && !view.canRedo && !view.readOnly,
          "New project is empty");
    check(QFile::exists(path + "/manifest.json") && QDir(path + "/Media").exists() &&
              QDir(path + "/Takes").exists(),
          "Portable project directory");
    rejects([&] { Project::create(path, "Collide"); }, "exists");
    rejects([&] { project->dispatch(view.command(Undo{})); }, "undo");
    auto invalid = sample();
    invalid.locator = "Media/../../private.mov";
    rejects([&] { project->dispatch(view.command(Edits{Insert{"shot", invalid.source}}, invalid)); },
            "managed");
    const auto add = view.command(Edits{Insert{"shot", sample().source}}, sample());
    view = project->dispatch(add);
    check(view.sequence.revision == 1 && view.sequence.clips.at(0).lead().range.size() == 240,
          "Import linked pair");
    check(view.media == sample() && view.canUndo, "Source persists");
    rejects([&] { project->dispatch(add); }, "revision");
    auto second = Project::open(path);
    check(second->read().readOnly, "One writer, other instances may read");
    rejects([&] { second->dispatch(view.command(Undo{})); }, "read-only");
    const auto trim = view.command(Edits{Trim{"shot", {0, 192}}});
    view = project->dispatch(trim);
    check(compile(view.sequence).audioSize() == 384000 && !view.canRedo, "Eight second program");
    check(second->read().sequence == view.sequence, "Second reader sees only committed revisions");
    second.reset();
    view = project->dispatch(view.command(Undo{}));
    check(view.sequence.revision == 3 && view.sequence.clips.at(0).lead().range.size() == 240 &&
              view.canRedo,
          "Undo trim");
    auto id = view.id;
    project.reset();
    project = Project::open(path);
    view = project->read();
    check(view.id == id && view.canRedo && view.name == "First 'film' – 01",
          "Stable name and redo survive close");
    view = project->dispatch(view.command(Redo{}));
    check(view.sequence.clips.at(0).lead().range == Span{0, 192} && view.sequence.revision == 4,
          "Redo after reopen");
    project->save();
    check(QFile::exists(path + "/project.backup.sqlite"),
          "Explicit save also checkpoints a recovery copy");
    project.reset();
    project = Project::open(path + "/project.sqlite");
    view = project->read();
    check(view.sequence.revision == 4 && view.sequence.clips.at(0).lead().range == Span{0, 192},
          "Saved cut");
    auto other = sample("other");
    other.digest = std::string(64, 'b');
    other.locator = "Media/" + other.digest + ".mov";
    rejects([&] { project->dispatch(view.command(Edits{Relink{"shot", other.source}}, other)); },
            "same original");
    check(project->read().sequence.revision == 4, "No new revision on rejected relink");
    auto located = sample("located");
    located.origin = Origin::Link;
    located.locator = "/Volumes/Media/Golden Hour.mov";
    view = project->dispatch(view.command(Edits{Relink{"shot", located.source}}, located));
    check(view.media == located && view.sequence.clips.at(0).lead().range.size() == 192,
          "Relink keeps cut");
    view = project->dispatch(view.command(Undo{}));
    check(view.media == sample(), "Undo restores original locator");
    view = project->dispatch(view.command(Edits{Lock{Lane::Audio, true}}));
    check(!view.canRedo && view.sequence.audio[0].locked, "Branch clears redo");
    rejects([&] { project->dispatch(view.command(Redo{})); }, "redo");
    rejects([&] { project->dispatch(view.command(Edits{Remove{"shot"}})); }, "locked");
    view = project->dispatch(view.command(Edits{Lock{Lane::Audio, false}, Remove{"shot"}}));
    check(!view.media && view.sequence.clips.empty(), "Removal doesn't retain a selected file");
    view = project->dispatch(view.command(Undo{}));
    check(view.media == sample() && view.sequence.audio[0].locked,
          "Undo whole operation with media intact");
    project->save();
}

void rollbackAndRecovery(const QString& root) {
    const QString path = root + "/Rollback.aureon";
    auto project = Project::create(path, "Rollback");
    auto view = project->read();
    auto cmd = view.command(Edits{Insert{"a", sample().source}}, sample());
    testSql(
        path + "/project.sqlite",
        "CREATE TRIGGER disk_full BEFORE INSERT ON history BEGIN SELECT RAISE(ABORT,'no space'); END;");
    rejects([&] { project->dispatch(cmd); }, "no space");
    check(project->read().sequence.revision == 0,
          "A failed last insert leaves the entire project untouched");
    testSql(path + "/project.sqlite", "DROP TRIGGER disk_full;");
    view = project->dispatch(cmd);
    project->save();
    const auto before = view.sequence;
    view = project->dispatch(view.command(Edits{Trim{"a", {1, 48}}}));
    project.reset();
    check(Project::open(path)->read().sequence == view.sequence,
          "Each edit is durable even without explicit Save");
    testSql(path + "/project.sqlite", "PRAGMA user_version=999;");
    rejects([&] { Project::open(path); }, "version");
    check(QFile::rename(path + "/project.sqlite", path + "/later.sqlite") &&
              QFile::copy(path + "/project.backup.sqlite", path + "/project.sqlite"),
          "Recover into test project");
    check(Project::open(path)->read().sequence == before, "Backup contains a consistent revision");
    testSql(path + "/project.sqlite",
            "UPDATE graphs SET data=replace(data,'[0,240,0,0]','[0,777,0,0]');");
    rejects([&] { Project::open(path)->read(); }, "bounds");
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        QTemporaryDir temp;
        check(temp.isValid(), "Need scratch area");
        const auto untrusted = temp.path() + "/Untrusted.aureon";
        Project::create(untrusted, "Project");
        testSql(untrusted + "/project.sqlite", "UPDATE project SET title='../unexpected'");
        rejects([&] { Project::open(untrusted); }, "name");
        rejects([&] { Project::create(temp.path() + "/Invalid.aureon", "../other"); }, "name");
        workflow(temp.path());
        rollbackAndRecovery(temp.path());
        rejects([&] { Project::open(temp.path()); }, "project");
    });
}

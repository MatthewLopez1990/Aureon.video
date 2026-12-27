#include "Project.hpp"
#include "Graph.hpp"
#include "MediaFile.hpp"
#include "Schema.hpp"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>

namespace aureon {
namespace {
using sql::Database;
using sql::Statement;
using sql::Transaction;

void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void validateTitle(const QString& name) {
    static const QRegularExpression unsafe(R"([/\\:*?"<>|\x00-\x1F])");
    require(!name.trimmed().isEmpty() && name.size() <= 120 && !name.startsWith('.') &&
                !name.endsWith('.') && !name.contains(unsafe),
            "Choose a project name of 1 to 120 characters without slashes, leading periods or special "
            "file characters.");
}

void writeManifest(const QString& folder, const Id& id) {
    const auto data = QJsonDocument(QJsonObject{{"schema", 1},
                                                {"project", QString::fromStdString(id)},
                                                {"application", "Aureon.video"}})
                          .toJson();
    QSaveFile manifest(folder + "/manifest.json");
    require(manifest.open(QIODevice::WriteOnly) && manifest.write(data) == data.size() &&
                manifest.commit(),
            "Cannot create project manifest.");
}

void initialize(const QString& folder, const QString& title) {
    require(QDir(folder).mkdir("Media") && QDir(folder).mkdir("Takes"),
            "Cannot create project folders.");
    Database db(folder + "/project.sqlite", SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE);
    Transaction create(db);
    db.exec(sql::schema);
    const auto id = newId();
    Statement insert(db, "INSERT INTO project VALUES(1,?,?,?)");
    insert.bind(1, id);
    insert.bind(2, title.toStdString());
    insert.bind(3, newId());
    insert.run();
    db.exec(sql::multiTrackSchema);
    create.commit();
    writeManifest(folder, id);
}

void verifyProject(const QString& folder, const Database& db) {
    Statement version(db, "PRAGMA user_version");
    require(version.row() && (version.integer(0) == 1 || version.integer(0) == 2),
            "Unsupported project version. Keep this folder intact.");
    QFile manifest(folder + "/manifest.json");
    require(!QFileInfo(manifest).isSymLink() && manifest.open(QIODevice::ReadOnly) &&
                manifest.size() <= 4096,
            "Missing or invalid project manifest.");
    const auto info = QJsonDocument::fromJson(manifest.readAll()).object();
    Statement identity(db, "SELECT id FROM project WHERE singleton=1");
    require(info["schema"].toInt() == 1 && identity.row() &&
                info["project"].toString().toStdString() == identity.text(0),
            "This manifest belongs to another project.");
}

struct Head {
    ProjectView view;
    int64_t current;
    int64_t previous;
    int64_t redo;
};

int schemaVersion(const Database& db) {
    Statement version(db, "PRAGMA user_version");
    require(version.row(), "Cannot read project version.");
    return version.integer(0);
}
void upgrade(const QString& folder, const Database& db) {
    QTemporaryDir stage(folder + "/.upgrade-XXXXXX");
    require(stage.isValid(), "Make room for a project backup before upgrading.");
    const auto path = stage.filePath("original.sqlite");
    db.backup(path);
    QString backup = folder + "/project.v1.sqlite";
    if (QFileInfo::exists(backup))
        backup = folder + "/project.v1-" + QString::fromStdString(newId()) + ".sqlite";
    require(QFile::rename(path, backup), "Cannot keep the original database before upgrading.");
    Transaction transaction(db);
    db.exec(sql::multiTrackSchema);
    transaction.commit();
}
void loadSources(ProjectView& view, const Database& db) {
    Statement files(db, "SELECT id FROM media ORDER BY rowid");
    while (files.row()) {
        require(view.library.size() < 10000, "This library is too large for this version.");
        auto id = files.text(0);
        view.library.emplace(id, sql::readMedia(db, id));
    }
}
void loadNames(ProjectView& view, const Database& db) {
    Statement names(db, "SELECT id,title FROM sequences ORDER BY rowid");
    while (names.row()) {
        require(view.sequences.size() < 512, "Too many draft sequences.");
        view.sequences.push_back({names.text(0), names.text(1)});
    }
}
void loadLegacy(const Statement& data, ProjectView& view) {
    auto& seq = view.sequence;
    seq.video[0].locked = data.integer(7);
    seq.audio[0].locked = data.integer(8);
    if (data.isNull(9))
        return;
    const auto it = view.library.find(data.text(10));
    require(it != view.library.end(), "The source is missing from the project.");
    seq.rate = it->second.source.rate;
    seq.clips.push_back(clipFrom(data.text(9), it->second.source, {data.integer(11), data.integer(12)}));
}
Head load(const Database& db, bool readOnly, bool old = false) {
    static constexpr auto legacySQL = R"sql(
        SELECT p.id,p.title,p.sequence,h.revision,s.id,coalesce(s.parent,0),coalesce(r.to_id,0),
               s.video_lock,s.audio_lock,s.clip,s.source,s.first_frame,s.last_frame
        FROM history h JOIN states s ON h.after_id=s.id JOIN project p ON p.singleton=1
        LEFT JOIN redo r ON r.from_id=s.id WHERE h.revision=(SELECT max(revision) FROM history)
    )sql";
    static constexpr auto currentSQL = R"sql(
        SELECT p.id,p.title,p.sequence,q.revision,s.id,coalesce(s.parent,0),coalesce(r.to_id,0),
               s.video_lock,s.audio_lock,s.clip,s.source,s.first_frame,s.last_frame
        FROM project p JOIN sequences q ON p.sequence=q.id JOIN states s ON q.state=s.id
        LEFT JOIN redo r ON r.from_id=s.id WHERE p.singleton=1
    )sql";
    Statement data(db, old ? legacySQL : currentSQL);
    require(data.row(), "This project has no committed revision.");
    auto previous = data.number(5), redo = data.number(6), state = data.number(4);
    ProjectView view{data.text(0), data.text(1), Sequence(data.text(2)),
                     {},           previous > 0, redo > 0,
                     readOnly,     {},           {}};
    validateTitle(QString::fromStdString(view.name));
    require(!QUuid(QString::fromStdString(view.id)).isNull(), "Invalid project identifier.");
    loadSources(view, db);
    if (old)
        view.sequences.push_back({view.sequence.id, "Main cut"});
    else
        loadNames(view, db);
    auto& seq = view.sequence;
    seq.revision = data.number(3);
    if (old || !sql::readGraph(db, state, seq, view.library))
        loadLegacy(data, view);
    validateSequence(seq);
    if (!seq.clips.empty())
        view.media = view.library.at(seq.clips.front().source.id);
    return {std::move(view), state, previous, redo};
}

void registerMedia(const Database& db, const Head& head, const Sequence& next, const Command& cmd) {
    auto files = head.view.library;
    for (const auto& file : cmd.incoming) {
        require(std::ranges::any_of(next.clips, [&](const auto& c) {
                    return c.source == file.source || (c.soundSource && *c.soundSource == file.source);
                }),
                "The imported file does not match this edit.");
        sql::insertMedia(db, file);
        files.emplace(file.source.id, file);
    }
    for (const auto& clip : next.clips) {
        auto file = files.find(clip.source.id);
        require(file != files.end() && file->second.source == clip.source,
                "New media needs an imported file.");
        if (clip.soundSource) {
            auto sfile = files.find(clip.soundSource->id);
            require(sfile != files.end() && sfile->second.source == *clip.soundSource,
                    "New media needs an imported audio file.");
        }
    }
    const auto* edits = std::get_if<Edits>(&cmd.operation);
    if (edits)
        for (const auto& edit : *edits)
            if (auto relink = std::get_if<Relink>(&edit)) {
                const auto& original = head.view.sequence.get(relink->clip);
                require(files.at(original.source.id).digest == files.at(relink->source.id).digest,
                        "Locate the same original to keep this cut.");
            }
}
int64_t saveState(const Database& db, const Sequence& seq, int64_t parent) {
    Statement row(db, "INSERT INTO states(parent) VALUES(?)");
    if (parent)
        row.bind(1, parent);
    row.run();
    const auto id = sqlite3_last_insert_rowid(db.get());
    sql::writeGraph(db, id, seq);
    return id;
}
void clearRedo(const Database& db, int64_t current) {
    Statement clear(db, "DELETE FROM redo WHERE from_id=?");
    clear.bind(1, current);
    clear.run();
}
std::pair<int64_t, std::string> transition(const Database& db, const Head& head, const Command& cmd) {
    if (auto edits = std::get_if<Edits>(&cmd.operation)) {
        auto seq = applyEdits(head.view.sequence, *edits);
        registerMedia(db, head, seq, cmd);
        clearRedo(db, head.current);
        return {saveState(db, seq, head.current), "edit"};
    }
    if (auto draft = std::get_if<Draft>(&cmd.operation)) {
        require(!draft->id.empty() && !draft->label.empty() && draft->label.size() <= 256,
                "Choose a draft name.");
        auto copy = head.view.sequence;
        copy.id = draft->id;
        auto root = saveState(db, copy, 0);
        if (draft->freshTimeline) {
            copy.retainedClock = !copy.followsSource();
            copy.canvasAnchor.clear();
            copy.clips.clear();
            copy.markers.clear();
            copy.markerNotes.clear();
            copy.layers.clear();
            copy.limiter = false;
            copy.audio = {};
            copy.video = {};
        }
        auto seq = draft->edits.empty() ? copy : applyEdits(copy, draft->edits);
        registerMedia(db, head, seq, cmd);
        return {draft->edits.empty() ? root : saveState(db, seq, root), "draft"};
    }
    require(cmd.incoming.empty(), "History navigation cannot add media.");
    if (std::holds_alternative<Undo>(cmd.operation)) {
        require(head.previous > 0, "Nothing to undo.");
        Statement track(db, "INSERT INTO redo VALUES(?,?)");
        track.bind(1, head.previous);
        track.bind(2, head.current);
        track.run();
        return {head.previous, "undo"};
    }
    require(head.redo > 0, "Nothing to redo.");
    clearRedo(db, head.current);
    return {head.redo, "redo"};
}
void activate(const Database& db, const Id& id) {
    Statement change(db, "UPDATE project SET sequence=? WHERE singleton=1 AND EXISTS(SELECT 1 FROM "
                         "sequences WHERE id=?)");
    change.bind(1, id);
    change.bind(2, id);
    change.run();
    require(sqlite3_changes(db.get()) == 1, "Unknown sequence.");
}
void record(const Database& db, const Head& head, const Command& cmd) {
    validateBase(head.view.sequence, cmd.sequence, cmd.base);
    const auto [after, kind] = transition(db, head, cmd);
    Statement op(db, "INSERT INTO history VALUES((SELECT max(revision)+1 FROM history),?,?,?,?,?)");
    op.bind(1, newId());
    op.bind(2, cmd.base);
    op.bind(3, kind);
    op.bind(4, head.current);
    op.bind(5, after);
    op.run();
    const auto revision = sqlite3_last_insert_rowid(db.get());
    if (auto draft = std::get_if<Draft>(&cmd.operation)) {
        Statement fork(db, "INSERT INTO sequences VALUES(?,?,?,?)");
        fork.bind(1, draft->id);
        fork.bind(2, draft->label);
        fork.bind(3, after);
        fork.bind(4, revision);
        fork.run();
        activate(db, draft->id);
    } else {
        Statement update(db, "UPDATE sequences SET state=?,revision=? WHERE id=?");
        update.bind(1, after);
        update.bind(2, revision);
        update.bind(3, cmd.sequence);
        update.run();
    }
}
} // namespace

struct Project::Store {
    explicit Store(QString path)
        : folder(std::move(path)), lock(folder + "/.writer.lock"), readOnly(!acquire()),
          db(folder + "/project.sqlite", readOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE) {
        verifyProject(folder, db);
        if (schemaVersion(db) == 1 && !readOnly) {
            load(db, true, true);
            upgrade(folder, db);
        }
    }
    bool acquire() {
        lock.setStaleLockTime(0);
        return lock.tryLock(0);
    }
    QString folder;
    QLockFile lock;
    bool readOnly;
    Database db;
};
Project::Project(std::unique_ptr<Store> value) : store(std::move(value)) {
}
Project::~Project() = default;
QString Project::folder() const {
    return store->folder;
}

std::unique_ptr<Project> Project::create(const QString& folder, const QString& title) {
    validateTitle(title.trimmed());
    const QFileInfo target(folder);
    require(!target.exists() && !target.isSymLink(), "A file or project with that name already exists.");
    require(QDir().mkpath(target.absolutePath()), "Cannot create the parent folder.");
    QTemporaryDir stage(target.absolutePath() + "/Aureon-creating-XXXXXX");
    require(stage.isValid(), "Cannot create a project here. Select a writable folder.");
    // Keep the dot-prefixed staging container private. Finder can retain its hidden metadata
    // across a rename, so only publish its normally named child.
    const auto prepared = stage.filePath("Project.aureon");
    require(QDir().mkdir(prepared), "Could not prepare the project folder.");
    initialize(QFileInfo(prepared).canonicalFilePath(), title.trimmed());
    require(QDir().rename(prepared, target.absoluteFilePath()), "Cannot finish creating the project.");
    return open(target.absoluteFilePath());
}

std::unique_ptr<Project> Project::open(const QString& path) {
    const QFileInfo target(path);
    const QString root = target.isDir() ? target.canonicalFilePath() : target.canonicalPath();
    const QFileInfo database(root + "/project.sqlite");
    require(!root.isEmpty() && (target.isDir() || target.fileName() == "project.sqlite") &&
                database.isFile() && !database.isSymLink(),
            "Choose an Aureon project folder or its project.sqlite file.");
    auto project = std::unique_ptr<Project>(new Project(std::make_unique<Store>(root)));
    project->read();
    return project;
}

Library Project::stageSnapshot(const QString& source, const QString& stage, bool recovery) {
    const auto snapshot = stage + "/project.sqlite";
    require(!QFileInfo::exists(snapshot) && !QFileInfo(snapshot).isSymLink(),
            "Choose an empty folder for the new project.");
    auto original = source + (recovery ? "/project.backup.sqlite" : "/project.sqlite");
    if (recovery && !QFileInfo::exists(original))
        original = source + "/project.v1.sqlite";
    require(QFileInfo(original).isFile() && !QFileInfo(original).isSymLink(),
            "Could not find a saved project database here.");
    Database input(original, SQLITE_OPEN_READONLY);
    verifyProject(source, input);
    input.backup(snapshot);
    Database output(snapshot, SQLITE_OPEN_READWRITE);
    output.exec("PRAGMA secure_delete=ON");
    Transaction tx(output);
    if (schemaVersion(output) == 1)
        output.exec(sql::multiTrackSchema);
    auto view = load(output, false).view;
    writeManifest(stage, view.id);
    if (!recovery) {
        for (const auto& [id, file] : view.library) {
            if (file.origin != Origin::Link)
                continue;
            auto managed = file;
            auto suffix = QFileInfo(QString::fromStdString(file.locator)).suffix().toLower();
            managed.origin = Origin::Copy;
            managed.locator = "Media/" + file.digest + "." + suffix.toStdString();
            validateFile(managed);
            Statement update(output, "UPDATE media SET locator=?,origin=? WHERE id=?");
            update.bind(1, managed.locator);
            update.bind(2, int(managed.origin));
            update.bind(3, id);
            update.run();
        }
    }
    tx.commit();
    // SQLite needs one internal temporary schema while rebuilding pages without old link paths.
    // Only the isolated destination connection is relaxed for this fixed statement.
    sqlite3_limit(output.get(), SQLITE_LIMIT_ATTACHED, 1);
    output.exec("VACUUM");
    sqlite3_limit(output.get(), SQLITE_LIMIT_ATTACHED, 0);
    Statement integrity(output, "PRAGMA quick_check(1)");
    require(integrity.row() && integrity.text(0) == "ok", "The saved project database needs repair.");
    return std::move(view.library);
}

ProjectView Project::read() const {
    Transaction transaction(store->db, false);
    auto state = load(store->db, store->readOnly, legacy());
    transaction.commit();
    return std::move(state.view);
}

const Database& Project::database() const {
    return store->db;
}
bool Project::legacy() const {
    return schemaVersion(database()) == 1;
}
void Project::writable() const {
    require(!store->readOnly, "This project is read-only. Close the other writer and reopen to edit.");
}
ProjectView Project::switchSequence(const Id& id) {
    writable();
    Transaction tx(database());
    activate(database(), id);
    auto view = load(database(), false).view;
    tx.commit();
    return view;
}
ProjectView Project::registerFile(const MediaFile& file, const std::vector<Document>& changes) {
    writable();
    Transaction tx(database());
    const auto current = load(database(), false);
    auto existing = current.view.library.find(file.source.id);
    if (existing == current.view.library.end())
        sql::insertMedia(database(), file);
    else
        require(existing->second == file, "Source ID is already in use.");
    writeDocuments(changes);
    auto view = load(database(), false).view;
    tx.commit();
    return view;
}
ProjectView Project::dispatch(const Command& command) {
    require(!store->readOnly, "This project is read-only. Close the other writer and reopen to edit.");
    Transaction transaction(store->db);
    record(store->db, load(store->db, false), command);
    auto result = load(store->db, false);
    transaction.commit();
    return std::move(result.view);
}

void Project::relocate(const std::map<Id, QString>& verified) {
    writable();
    Transaction tx(database());
    const auto view = load(database(), false).view;
    for (const auto& [id, path] : verified) {
        auto file = view.library.at(id);
        require(file.origin == Origin::Link, "Only linked originals can move.");
        file.locator = path.toStdString();
        validateFile(file);
        Statement update(database(), "UPDATE media SET locator=? WHERE id=?");
        update.bind(1, file.locator);
        update.bind(2, id);
        update.run();
    }
    tx.commit();
}
void Project::save() const {
    require(!store->readOnly, "Cannot save a read-only project.");
    QTemporaryDir stage(folder() + "/.backup-XXXXXX");
    require(stage.isValid(), "Cannot make a recovery copy here.");
    const auto path = stage.filePath("snapshot.sqlite");
    store->db.backup(path);
    QFile snapshot(path);
    const auto backup = folder() + "/project.backup.sqlite";
    QSaveFile output(backup);
    require(!QFileInfo(backup).isSymLink() && snapshot.open(QIODevice::ReadOnly) &&
                output.open(QIODevice::WriteOnly),
            "Cannot open the recovery copy.");
    while (!snapshot.atEnd()) {
        const auto chunk = snapshot.read(1024 * 1024);
        require(!chunk.isEmpty() && output.write(chunk) == chunk.size(),
                "Cannot write the recovery copy.");
    }
    require(output.commit(), "Cannot save the recovery copy.");
}
} // namespace aureon

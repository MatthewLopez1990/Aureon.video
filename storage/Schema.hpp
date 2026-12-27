#pragma once
namespace aureon::sql {
// Each operation records both state IDs. Undo and redo append revisions without rewriting the cut.
inline constexpr auto schema = R"sql(
CREATE TABLE project (
    singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    id TEXT NOT NULL, title TEXT NOT NULL, sequence TEXT NOT NULL
) STRICT;
CREATE TABLE media (
    id TEXT PRIMARY KEY, digest TEXT NOT NULL, name TEXT NOT NULL, locator TEXT NOT NULL,
    origin INTEGER NOT NULL CHECK(origin BETWEEN 0 AND 2),
    width INTEGER NOT NULL, height INTEGER NOT NULL, rate_num INTEGER NOT NULL, rate_den INTEGER NOT NULL,
    frames INTEGER NOT NULL, has_audio INTEGER NOT NULL CHECK(has_audio IN (0,1)), streams TEXT NOT NULL
) STRICT;
CREATE TABLE states (
    id INTEGER PRIMARY KEY, parent INTEGER REFERENCES states(id),
    video_lock INTEGER NOT NULL DEFAULT 0 CHECK(video_lock IN (0,1)),
    audio_lock INTEGER NOT NULL DEFAULT 0 CHECK(audio_lock IN (0,1)),
    clip TEXT, source TEXT REFERENCES media(id), first_frame INTEGER, last_frame INTEGER,
    CHECK ((clip IS NULL AND source IS NULL AND first_frame IS NULL AND last_frame IS NULL)
        OR (clip IS NOT NULL AND source IS NOT NULL AND first_frame >= 0 AND last_frame > first_frame))
) STRICT;
CREATE TABLE history (
    revision INTEGER PRIMARY KEY, operation_id TEXT NOT NULL UNIQUE, base INTEGER, kind TEXT NOT NULL,
    before_id INTEGER REFERENCES states(id), after_id INTEGER NOT NULL REFERENCES states(id)
) STRICT;
CREATE TABLE redo (
    from_id INTEGER PRIMARY KEY REFERENCES states(id), to_id INTEGER NOT NULL REFERENCES states(id)
) STRICT;
INSERT INTO states(id) VALUES(1);
INSERT INTO history(revision,operation_id,kind,after_id) VALUES(0,'initial','create',1);
PRAGMA user_version=1;
)sql";
} // namespace aureon::sql

namespace aureon::sql {
inline constexpr auto multiTrackSchema = R"sql(
CREATE TABLE graphs (
    state INTEGER PRIMARY KEY REFERENCES states(id), data TEXT NOT NULL
) STRICT;
CREATE TABLE sequences (
    id TEXT PRIMARY KEY, title TEXT NOT NULL, state INTEGER NOT NULL REFERENCES states(id),
    revision INTEGER NOT NULL REFERENCES history(revision)
) STRICT;
INSERT INTO sequences SELECT project.sequence,'Main cut',history.after_id,history.revision
FROM project JOIN history ON history.revision=(SELECT max(revision) FROM history);
CREATE TABLE documents(
    key TEXT PRIMARY KEY, version INTEGER NOT NULL, body TEXT NOT NULL
) STRICT;
PRAGMA user_version=2;
)sql";
}

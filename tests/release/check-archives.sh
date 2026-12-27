#!/bin/bash
# Verify the files users will extract, including project integrity and the matching dependency archives.
set -euo pipefail
cd "$(dirname "$0")/../.."
dir="${1:?Pass the folder containing the release files}"
version="${2:?Pass the release version}"
prefix="$dir/Aureon.video-$version"
stage="$(mktemp -d "${TMPDIR:-/tmp}/AureonArchives.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT
for package in examples third-party-sources; do
    unzip -tq "$prefix-$package.zip"
    unzip -q "$prefix-$package.zip" -d "$stage"
done
examples="$stage/Aureon.video Examples"
source="$stage/Aureon.video Sources"
(cd "$source" && shasum -a 256 -c SHA256SUMS.txt)
(cd "$source/Qt" && shasum -a 256 -c ../scripts/qt-sources.sha256)
for doc in LICENSE THIRD_PARTY_NOTICES.md scripts/release/media.sh scripts/release/seal.sh scripts/release/Microphone.entitlements scripts/media-options.sh scripts/qt-sources.sha256; do
    cmp "$doc" "$source/$doc"
done
test -s "$source/Media/ffmpeg-9.1.tar.xz"
test -s "$source/Media/x264-src.tar.gz"
test -s "$source/SQLite/sqlite-amalgamation-3550000.zip"
python3 - "$examples" <<'PY'
from pathlib import Path
import json, re, sqlite3, sys
root=Path(sys.argv[1])
projects=sorted(root.glob("*.aureon"))
assert [p.stem for p in projects] == ["Before the Rain","First Snow","Golden Hour"]
for project in projects:
    manifest=json.loads((project/"manifest.json").read_text())
    assert manifest["application"]=="Aureon.video" and manifest["project"]
    for db in ("project.sqlite", "project.backup.sqlite"):
        path=project/db
        conn=sqlite3.connect(path.resolve().as_uri()+"?mode=ro&immutable=1",uri=True)
        assert conn.execute("PRAGMA integrity_check").fetchall() == [("ok",)]
        assert not conn.execute("PRAGMA foreign_key_check").fetchall()
        conn.close()
        if re.search(rb'/(Users|private|Volumes|home)/|[A-Za-z]:\\Users\\|PRIVATE KEY-----',path.read_bytes()):
            raise SystemExit("Unexpected local information in "+project.name)
    for item in project.rglob("*"):
        assert not item.is_symlink() and not item.name.startswith(".")
        if item.is_file():
            assert item.suffix in {".json",".sqlite",".png",".mov",".wav"}
print("Verified projects, backups and portable paths.")
PY
build="${BUILD_DIR:-build}"
"$build/verify_movie" "$examples/Golden Hour.mp4" 0 192
"$build/verify_movie" "$examples/Before the Rain.mp4" 0 288 --rain
"$build/verify_movie" "$examples/First Snow.mp4" 0 288 --winter
# Reopen a disposable extracted project, make an edit, undo, save and render a fresh cut offline.
for title in 'Golden Hour' 'Before the Rain' 'First Snow'; do
    frames=288
    if [[ "$title" = 'Golden Hour' ]]; then frames=192; fi
    /usr/bin/sandbox-exec -p '(version 1) (allow default) (deny network*)' \
        "$build/move_check" "$examples/$title.aureon" "$frames" "$stage/$title.mp4"
done

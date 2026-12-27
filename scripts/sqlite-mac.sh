#!/bin/bash
# Keep the same upstream database implementation on both main editor targets. Some macOS
# file-provider directories reject the system library's extra vnode guard during an offline save.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD/.deps/sqlite"
src="$root/sqlite-amalgamation-3550000"
mkdir -p "$root"
if [[ ! -f "$root/source.zip" ]]; then
    if [[ "${1:-}" != --setup ]]; then echo 'Run scripts/build-mac.sh --setup for SQLite.' >&2; exit 1; fi
    curl -fLsS --retry 3 https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip -o "$root/source.zip"
fi
python3 - "$root/source.zip" <<'PY'
import hashlib
import sys
with open(sys.argv[1], "rb") as source:
    if hashlib.sha3_256(source.read()).hexdigest() != "d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214":
        raise SystemExit("Unexpected SQLite archive")
PY
if [[ ! -e "$src/sqlite3.c" || "$root/source.zip" -nt "$root/libsqlite3.a" ]]; then
    unzip -qo "$root/source.zip" -d "$root"
fi
if [[ ! -e "$root/libsqlite3.a" || "$src/sqlite3.c" -nt "$root/libsqlite3.a" || "$0" -nt "$root/libsqlite3.a" ]]; then
    clang -O2 -DSQLITE_OMIT_LOAD_EXTENSION -fvisibility=hidden -c "$src/sqlite3.c" -o "$root/sqlite3.o"
    ar rcs "$root/libsqlite3.a" "$root/sqlite3.o"
fi

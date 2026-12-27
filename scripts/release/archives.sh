#!/bin/bash
# Collect only the named, offline sample projects and verified upstream source distributions.
set -euo pipefail
cd "$(dirname "$0")/../.."
tools="${TOOLS:-$HOME/Library/Caches/video.aureon.build}"
media="${MEDIA_BUILD_DIR:-$PWD/.deps/universal-media}"
demo="${1:?Pass a Golden Hour demonstration directory}"
films="${2:?Pass a directory containing Before the Rain and First Snow}"
target="${3:?Pass a directory for release assets}"
build="${BUILD_DIR:-build}"
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
test -n "$version"
mkdir -p "$target"
target="$(cd "$target" && pwd)"
prefix="$target/Aureon.video-$version"
for name in examples third-party-sources; do
    file="$prefix-$name.zip"
    test ! -e "$file" && test ! -L "$file" || { echo "Already exists $file" >&2; exit 1; }
done
stage="$(mktemp -d "$target/Aureon-archives.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT
examples="$stage/Aureon.video Examples"
src="$stage/Aureon.video Sources"
mkdir -p "$examples" "$src/Qt" "$src/Media" "$src/SQLite" "$src/scripts/release" "$src/docs/notices"
for name in "Before the Rain" "First Snow"; do
    cp -R "$films/$name.aureon" "$examples/"
    cp "$films/$name.mp4" "$examples/"
done
cp -R "$demo/Golden Hour.aureon" "$examples/"
cp "$demo/Golden Hour - r4.mp4" "$examples/Golden Hour.mp4"
cp docs/release/EXAMPLES.txt "$examples/Start Here.txt"
cp LICENSE "$examples/"
if find "$examples" -type l -print | grep -q .; then
    echo 'Use portable examples without links.' >&2
    exit 1
fi

# Verify the same source bytes the compiler consumed. This operation must stay offline.
while read -r digest file; do
    cp "$tools/sources/$file" "$src/Qt/"
    (cd "$src/Qt" && echo "$digest  $file" | shasum -a 256 -c -)
done <scripts/qt-sources.sha256
cp "$media/ffmpeg-9.1.tar.xz" "$media/x264-src.tar.gz" "$src/Media/"
(cd "$src/Media" && shasum -a 256 -c - <<'DIGESTS'
1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433  ffmpeg-9.1.tar.xz
cd71a7515b0e9a012e1ac9b1f8415bebcaf6fc97d4db32286642ac4c0fbe24f9  x264-src.tar.gz
DIGESTS
)
sqlite="$src/SQLite/sqlite-amalgamation-3550000.zip"
cp .deps/sqlite/source.zip "$sqlite"
python3 - "$sqlite" <<'PY'
import hashlib,sys
from pathlib import Path
if hashlib.sha3_256(Path(sys.argv[1]).read_bytes()).hexdigest() != "d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214":
    raise SystemExit("SQLite source digest mismatch")
PY
cp scripts/media-options.sh scripts/qt-sources.sha256 scripts/sqlite-mac.sh scripts/review-qt.sh "$src/scripts/"
cp scripts/release/{apple,build-app,media,seal}.sh scripts/release/Microphone.entitlements "$src/scripts/release/"
cp -R docs/notices/common docs/notices/macOS "$src/docs/notices/"
cp docs/DEPENDENCIES.md docs/RELEASE.md "$src/docs/"
cp LICENSE THIRD_PARTY_NOTICES.md "$src/"
cp docs/release/SOURCES.txt "$src/Start Here.txt"
(cd "$src" && shasum -a 256 Qt/* Media/* SQLite/* >SHA256SUMS.txt)
(
    cd "$stage"
    zip -X -q -r examples.zip 'Aureon.video Examples' -x '*/.DS_Store'
    zip -X -0 -q -r third-party-sources.zip 'Aureon.video Sources' -x '*/.DS_Store'
)
for name in examples third-party-sources; do
    mv -n "$stage/$name.zip" "$prefix-$name.zip"
    test ! -e "$stage/$name.zip"
done

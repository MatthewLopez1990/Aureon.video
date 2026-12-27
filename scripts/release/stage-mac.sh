#!/bin/bash
# Stage only signed, notarized and verified downloads. Publishing stays a separate action.
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# -eq 4 ]] || { echo 'Usage: stage-mac.sh MAC_BUILD PRACTICE_DIR EXAMPLES_DIR NEW_ASSET_DIR' >&2; exit 2; }
build="${BUILD_DIR:-build}"
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo 'Build the editor first.' >&2; exit 1; }
base="Aureon.video-$version"
dmg="$base-macOS-universal.dmg"
target="$4"
[[ ! -e "$target" && ! -L "$target" ]] || { echo 'Choose a new upload folder.' >&2; exit 1; }
tests/release/check-docs.sh "$version"
test -f "$1/$dmg" || { echo "Missing signed image $dmg." >&2; exit 1; }
source scripts/release/apple.sh
check_distribution_signature "$1/$dmg"
mkdir -p "$(dirname "$target")"
scratch="$(mktemp -d "$(dirname "$target")/Aureon-downloads.XXXXXXXX")"
trap 'rm -rf "$scratch"' EXIT
stage="$scratch/files"
scripts/release/archives.sh "$2" "$3" "$stage"
cp "$1/$dmg" "$stage/$dmg"
chmod 0644 "$stage/$dmg" "$stage/$base-examples.zip" "$stage/$base-third-party-sources.zip"
(cd "$stage" && shasum -a 256 "$dmg" "$base-examples.zip" "$base-third-party-sources.zip" > SHA256SUMS.txt)
chmod 0644 "$stage/SHA256SUMS.txt"
tests/release/check-downloads.sh "$stage" "$version"
mv -n "$stage" "$target"
test ! -e "$stage"
printf 'Verified v%s release files in %s\n' "$version" "$target"

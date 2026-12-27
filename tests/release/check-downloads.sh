#!/bin/bash
# Use the same release gate on the upload folder, draft downloads and the published files.
set -euo pipefail
dir="$(cd "${1:?Pass a folder containing the release downloads}" && pwd)"
version="${2:?Pass the expected application version without a v prefix}"
cd "$(dirname "$0")/../.."
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo 'Use a numeric release version.' >&2; exit 2; }
base="Aureon.video-$version"
disk="$base-macOS-universal.dmg"
items=("$disk" "$base-examples.zip" "$base-third-party-sources.zip")
for file in "${items[@]}" SHA256SUMS.txt; do
    if [[ ! -f "$dir/$file" || ! -s "$dir/$file" || -L "$dir/$file" ]]; then
        echo "Missing or invalid release file $file" >&2
        exit 1
    fi
done
if [[ "$(find "$dir" -mindepth 1 -maxdepth 1 -print | wc -l)" -ne 4 ]]; then
    echo 'The upload folder must contain exactly the three packages and their checksums.' >&2
    exit 1
fi
# Hash known filenames. Never follow arbitrary paths from downloaded checksum text.
(cd "$dir" && shasum -a 256 "${items[@]}" | cmp - SHA256SUMS.txt) || {
    echo 'The release checksums must match the exact DMG, examples and source ZIP, in that order.' >&2
    exit 1
}
echo "All downloads match the v$version checksums."
tests/release/check-dmg.sh "$dir/$disk" "$version" --distribution
tests/release/check-archives.sh "$dir" "$version"
tests/release/check-docs.sh "$version"
echo "Verified all v$version downloads."

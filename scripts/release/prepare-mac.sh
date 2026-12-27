#!/bin/bash
# Default to local testing. Only --distribution signs and submits the app and image to Apple.
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:?Use a new output directory for this build}"
case "$#:${2:-}" in
    1:) distribution=no ;;
    2:--distribution)
        source scripts/release/apple.sh
        distribution_preflight
        distribution=yes
        ;;
    *) echo 'Usage: prepare-mac.sh NEW_DIRECTORY [--distribution]' >&2; exit 2 ;;
esac
mkdir -p "$(dirname "$out")"
mkdir "$out"
out="$(cd "$out" && pwd)"
export BUILD_DIR="${BUILD_DIR:-$PWD/build-universal}"
export QT_ROOT="${QT_ROOT:-$PWD/build-tools/Qt/6.10.2/macos}"
export MEDIA_TOOLS="${MEDIA_BUILD_DIR:-$PWD/.deps/universal-media}"
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
test -x "$MEDIA_TOOLS/ffmpeg" && test -x "$MEDIA_TOOLS/ffprobe" || {
    echo 'Run scripts/release/media.sh first.' >&2
    exit 1
}
scripts/release/build-app.sh
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$BUILD_DIR/CMakeCache.txt")"
test -n "$version"
app="$out/Aureon.video.app"
base="Aureon.video-$version-macOS-universal"
stage="$(mktemp -d "$out/Packaging.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT
dmg="$stage/$base.dmg"
scripts/package-mac.sh "$app"
scripts/review-qt.sh "$app" "$QT_ROOT" "$out/qt-review"
diff -qr docs/notices/macOS "$out/qt-review"
scripts/release/artwork.sh "$out/artwork"
if [[ "$distribution" = yes ]]; then
    # Staple the app first so its ticket travels with the copy after the disk is ejected.
    sign_product app "$app"
    archive="$stage/NotarySubmission.zip"
    /usr/bin/ditto -c -k --keepParent "$app" "$archive"
    notarize_and_staple "$archive" "$app" "$out/app-notary.plist"
    check_distribution_signature "$app"
    /usr/bin/syspolicy_check distribution "$app"
    /usr/sbin/spctl --assess --type execute --verbose=2 "$app"
fi
scripts/release/dmg.sh "$app" "$out/artwork" "$dmg"
if [[ "$distribution" = yes ]]; then
    sign_product dmg "$dmg"
    notarize_and_staple "$dmg" "$dmg" "$out/dmg-notary.plist"
    tests/release/check-dmg.sh "$dmg" "$version" --distribution
    name="$base.dmg"
else
    tests/release/check-dmg.sh "$dmg" "$version"
    name="$base-local.dmg"
fi
mv -n "$dmg" "$out/$name"
test ! -e "$dmg"
echo "Created $out/$name"

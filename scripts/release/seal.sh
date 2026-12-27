#!/bin/bash
# Default to a local integrity seal. Distribution signing must be requested explicitly.
set -euo pipefail
app="${1:?Pass an assembled Aureon.video app or DMG}"
case "$#:${2:-}" in
    1:) flags=(--sign - --timestamp=none) ;;
    2:--distribution)
        source "$(dirname "$0")/apple.sh"
        identity="$(distribution_identity)"
        flags=(--sign "$identity" --timestamp)
        if [[ -n "${AUREON_SIGNING_KEYCHAIN:-}" ]]; then
            flags+=(--keychain "$AUREON_SIGNING_KEYCHAIN")
        fi
        if [[ "$app" == *.dmg && -f "$app" ]]; then
            /usr/bin/hdiutil verify "$app" >/dev/null
            exec /usr/bin/codesign --force "${flags[@]}" --identifier video.aureon.editor.dmg "$app"
        fi
        flags+=(--options runtime)
        ;;
    *) echo 'Usage: seal.sh APP [--distribution] or seal.sh DMG --distribution' >&2; exit 2 ;;
esac
test "$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$app/Contents/Info.plist")" = video.aureon.editor
seal_component() {
    /usr/bin/codesign --force "${flags[@]}" "$1"
}
for plugin in "$app"/Contents/PlugIns/*/*.dylib; do
    seal_component "$plugin"
done
for framework in "$app"/Contents/Frameworks/*.framework; do
    seal_component "$framework"
done
for helper in LocalWriter LocalIllustrator LocalListener ffmpeg ffprobe; do
    seal_component "$app/Contents/MacOS/$helper"
done
# Only the editor captures speech. Helpers, plugins and frameworks get no device entitlement.
if /usr/bin/plutil -extract NSMicrophoneUsageDescription raw -o - "$app/Contents/Info.plist" >/dev/null 2>&1; then
    flags+=(--entitlements "$(dirname "$0")/Microphone.entitlements")
fi
seal_component "$app"
/usr/bin/codesign --verify --deep --strict --verbose=1 "$app"

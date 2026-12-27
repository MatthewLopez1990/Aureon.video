#!/bin/bash
# Mount a disk read-only and exercise a copied app after the source volume has gone away.
set -euo pipefail
cd "$(dirname "$0")/../.."
dmg="${1:?Pass a disk image file}"
version="${2:?Pass a version}"
case "$#:${3:-}" in
    2:) distribution=no ;;
    3:--distribution)
        source scripts/release/apple.sh
        check_distribution_signature "$dmg"
        /usr/sbin/spctl --assess --type open --context context:primary-signature --verbose=2 "$dmg"
        distribution=yes
        ;;
    *) echo 'Usage: check-dmg.sh DMG VERSION [--distribution]' >&2; exit 2 ;;
esac
tools="${DMG_TOOLS:-$PWD/.deps/dmg}"
stage="$(mktemp -d "${TMPDIR:-/tmp}/AureonInstall.XXXXXXXX")"
mount="$stage/Aureon.video"
copy="$stage/Test Applications/Aureon.video.app"
mounted=no
finish_check() {
    if [[ "$mounted" = yes ]]; then diskutil eject "$mount" || return 1; fi
    rm -rf "$stage"
}
trap finish_check EXIT
# Never remove the caller's disk image. Test exactly what happens after a user
# ejects the volume and removes the downloaded installer.
download="$stage/Downloaded installer.dmg"
ditto "$dmg" "$download"
hdiutil verify "$download" >/dev/null
diskutil image attach --nobrowse --readOnly --mountPoint "$mount" "$download" >/dev/null
mounted=yes
test -d "$mount/Aureon.video.app"
test "$(readlink "$mount/Applications")" = /Applications
test -s "$mount/.VolumeIcon.icns"
test -s "$mount/.background.tiff"
"$tools/bin/python" - "$mount" <<'PY'
from pathlib import Path
import sys
from ds_store import DSStore
root = Path(sys.argv[1])
assert {p.name for p in root.iterdir() if not p.name.startswith(".")} == {"Aureon.video.app", "Applications"}
with DSStore.open(str(root/".DS_Store"),"r") as db:
    assert db["Aureon.video.app"]["Iloc"] == (164,202)
    assert db["Applications"]["Iloc"] == (516,202)
    window, icons = db["."]["bwsp"], db["."]["icvp"]
    assert "{680, 410}" in window["WindowBounds"]
    assert not any(window[k] for k in ("ShowSidebar","ShowToolbar","ShowStatusBar","ShowPathbar"))
    assert icons["backgroundType"] == 2 and icons["backgroundImageAlias"]
    assert icons["iconSize"] == 120 and icons["arrangeBy"] == "none" and icons["labelOnBottom"]
print("Finder layout, app, Applications link, icon and background verified.")
PY
codesign --verify --deep --strict "$mount/Aureon.video.app"
if [[ "$distribution" = yes ]]; then
    check_distribution_signature "$mount/Aureon.video.app"
    /usr/sbin/spctl --assess --type execute --verbose=2 "$mount/Aureon.video.app"
fi
/usr/bin/sandbox-exec -p '(version 1) (allow default) (deny network*)' \
    "$mount/Aureon.video.app/Contents/MacOS/Aureon.video" --verify-install-state | grep -Fx INSTALL_GUIDE_OK
mkdir -p "$(dirname "$copy")"
ditto "$mount/Aureon.video.app" "$copy"
diskutil eject "$mount" >/dev/null
mounted=no
rm "$download"
test ! -e "$download" && test ! -e "$mount/Aureon.video.app"
test -d "$copy" && test ! -L "$copy"
if [[ "$distribution" = yes ]]; then
    tests/release/check-app.sh "$copy" "$version" --distribution
else
    tests/release/check-app.sh "$copy" "$version"
fi
# Launch the copied .app by path as Finder does. A direct executable probe alone
# cannot detect Launch Services reopening a stale copy on the disk image.
/usr/bin/open -n -g -W --stdout "$stage/launch.out" --stderr "$stage/launch.err" "$copy" --args --measure-fresh
grep -Fxq PICKER_READY "$stage/launch.out" || {
    echo "Launch Services did not open Projects after removing the installer." >&2
    cat "$stage/launch.err" >&2
    exit 1
}
echo "Launch Services opened Projects after ejection and removal."
if [[ "$distribution" = yes ]]; then
    echo 'Verified Developer ID, notarization and standalone operation after removing the installer.'
else
    echo 'Verified local operation after removing the installer. Download trust was not tested.'
fi

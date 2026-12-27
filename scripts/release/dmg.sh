#!/bin/bash
# Package and verify a local build. This never uploads a file or contacts Apple.
set -euo pipefail
cd "$(dirname "$0")/../.."
export DMG_TOOLS="${DMG_TOOLS:-$PWD/.deps/dmg}"
if [[ "${1:-}" == --setup ]]; then
    if [[ ! -x "$DMG_TOOLS/bin/python" ]]; then uv venv --python 3.13 "$DMG_TOOLS"; fi
    uv pip install --python "$DMG_TOOLS/bin/python" dmgbuild==2.0.0 ds-store==1.3.4 mac-alias==2.2.4
    exit
fi
app="${1:?Pass the assembled .app}"
art="${2:?Pass a directory made by artwork.sh}"
target="${3:?Pass a new .dmg filename}"
test ! -e "$target" && test ! -L "$target" || { echo 'Choose a new disk image name.' >&2; exit 1; }
test -x "$DMG_TOOLS/bin/dmgbuild" || { echo 'Run scripts/release/dmg.sh --setup first.' >&2; exit 1; }
codesign --verify --deep --strict "$app"
tests/release/check-artwork.sh "$art"
mkdir -p "$(dirname "$target")"
stage="$(mktemp -d "$(dirname "$target")/Aureon-disk.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT
"$DMG_TOOLS/bin/python" - "$app" "$art" "$stage/settings.json" <<'PY'
from pathlib import Path
import json, sys
app, art, settings = (Path(p).resolve() for p in sys.argv[1:])
spec = {
    "title":"Aureon.video", "format":"UDZO", "filesystem":"HFS+",
    "background":str(art / "background.png"), "icon":str(app / "Contents/Resources/Aureon.icns"),
    "window":{"position":{"x":160,"y":150}, "size":{"width":680,"height":410}},
    "icon-size":120, "text-size":14,
    "contents":[
        {"type":"file","path":str(app),"name":"Aureon.video.app","x":164,"y":202},
        {"type":"link","path":"/Applications","name":"Applications","x":516,"y":202}
    ]
}
settings.write_text(json.dumps(spec))
PY
"$DMG_TOOLS/bin/dmgbuild" -s "$stage/settings.json" Aureon.video "$stage/Aureon.video.dmg"
hdiutil verify "$stage/Aureon.video.dmg" >/dev/null
mv -n "$stage/Aureon.video.dmg" "$target"
test ! -e "$stage/Aureon.video.dmg"
echo "Created $target"

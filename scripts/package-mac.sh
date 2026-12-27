#!/bin/bash
# Package a standalone app. The named staging directory is always new.
set -euo pipefail
cd "$(dirname "$0")/.."
build="${BUILD_DIR:-build}"
qt="${QT_ROOT:-$PWD/build-tools/Qt/6.10.2/macos}"
destination="${1:-$PWD/output/Aureon.video.app}"
media="${MEDIA_TOOLS:-$PWD/.deps/media/ffmpeg-9.1}"
source scripts/media-options.sh
for tool in ffmpeg ffprobe; do
    test -x "$media/$tool" || { echo "Build local media tools with scripts/media-mac.sh first."; exit 1; }
    check_media_tool "$media/$tool"
    if otool -arch all -L "$media/$tool" | grep '^[[:space:]]' | grep -Ev '^[[:space:]]+(/usr/lib/|/System/Library/)'; then
        echo 'A media dependency is missing from the bundle.' >&2
        exit 1
    fi
done
if [[ -e "$destination" || -L "$destination" ]]; then
    echo "Already exists. Supply another .app destination to preserve this build."
    exit 1
fi
mkdir -p "$(dirname "$destination")"
stage="$(mktemp -d "$(dirname "$destination")/Aureon-stage.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
app="$stage/Aureon.video.app"
# Synced build folders may attach Finder metadata that codesign refuses. Copy only
# the build products into the new signing stage, leaving the original bundle alone.
ditto --norsrc --noextattr "$build/Aureon.video.app" "$app"
for tool in ffmpeg ffprobe; do
    cp "$media/$tool" "$app/Contents/MacOS/"
done
test -x "$app/Contents/MacOS/LocalWriter"
test -x "$app/Contents/MacOS/LocalIllustrator"
test -x "$app/Contents/MacOS/LocalListener"
mkdir -p "$app/Contents/Resources/Notices"
cp LICENSE THIRD_PARTY_NOTICES.md docs/notices/common/* docs/notices/macOS/* "$app/Contents/Resources/Notices/"
if [[ -f docs/DEPENDENCIES.md ]]; then cp docs/DEPENDENCIES.md "$app/Contents/Resources/Notices/"; fi
# Qt's default set includes unused database drivers and network adapters. Load only Cocoa,
# image codecs, Apple TLS and the native audio backend in addition to the scanned QML imports.
for plugin in tls/libqsecuretransportbackend platforms/libqcocoa imageformats/libqjpeg imageformats/libqsvg imageformats/libqwebp imageformats/libqgif multimedia/libdarwinmediaplugin; do
    mkdir -p "$app/Contents/PlugIns/${plugin%/*}"
    cp "$qt/plugins/$plugin.dylib" "$app/Contents/PlugIns/$plugin.dylib"
done
cat >"$app/Contents/Resources/qt.conf" <<'CONF'
[Paths]
Plugins = PlugIns
QmlImports = Resources/qml
CONF
/usr/bin/sandbox-exec -p '(version 1) (allow default) (deny network*)' \
    "$qt/bin/macdeployqt" "$app" -qmldir=apps/desktop/ui -no-plugins -no-strip >"$stage/deploy.log" 2>&1 || {
    cat "$stage/deploy.log"
    exit 1
}
if grep -E 'ERROR:|WARNING:' "$stage/deploy.log"; then exit 1; fi
# macdeployqt follows optional QML imports. Keep the selected Basic style and the transitive
# framework dependencies of this app and its runtime plugins. Work only on this stage.
python3 - "$app/Contents" "$stage" <<'PY'
from pathlib import Path
from subprocess import check_output
import re, sys
root, stage = map(Path,sys.argv[1:])
qml = root/"Resources/qml"
keep = {"QML","QtCore","QtQuick","QtQuick/Layouts","QtQuick/Shapes","QtQuick/Effects",
        "QtQuick/Window","QtQuick/Templates","QtQuick/Dialogs","QtQuick/Dialogs/quickimpl",
        "QtQuick/Controls","QtQuick/Controls/Basic","QtQuick/Controls/Basic/impl",
        "QtQuick/Controls/impl","Qt/labs/folderlistmodel","QtQml","QtQml/Models","QtQml/WorkerScript"}
plugins = set()
for entry in sorted(qml.rglob("qmldir"),key=lambda i:len(i.parts), reverse=True):
    module = str(entry.parent.relative_to(qml))
    if module in keep:
        plugins.update("lib"+p+".dylib" for p in re.findall(r"^(?:optional )?plugin (\w+)",entry.read_text(),re.M))
    else:
        entry.parent.rename(stage/("unused-"+module.replace("/","-")))
# Deployment can leave a partial optional style directory with no qmldir. Such a directory
# would otherwise retain a dangling plugin symlink after its framework is omitted.
controls = qml/"QtQuick/Controls"
for child in controls.iterdir():
    if child.is_dir() and child.name not in ("Basic","impl"):
        child.rename(stage/("optional-style-"+child.name))
for lib in (root/"PlugIns/quick").glob("*.dylib"):
    if lib.name not in plugins:
        lib.rename(stage/lib.name)
needed=set()
todo=list((root/"PlugIns").rglob("*.dylib")) + [root/"MacOS/Aureon.video"]
while todo:
    lib=todo.pop()
    links=check_output(["otool","-L",lib],text=True)
    for name in re.findall(r"/(Qt[A-Za-z0-9_]+)\.framework/",links):
        if name not in needed:
            needed.add(name)
            todo.append(root/"Frameworks"/(name+".framework")/"Versions/A"/name)
for framework in (root/"Frameworks").glob("Qt*.framework"):
    if framework.stem not in needed:
        framework.rename(stage/framework.name)
for item in root.rglob("*"):
    if item.is_symlink() and (not item.exists() or not item.resolve().is_relative_to(root.resolve())):
        raise SystemExit(f"Invalid application dependency link at {item.relative_to(root)}")
PY

scripts/release/seal.sh "$app"
exe="$app/Contents/MacOS/Aureon.video"
# Test the actual assembled bundle without access to SDK plugins or the network.
policy='(version 1) (allow default) (deny network*) (deny file-read* (subpath (param "SDK_PATH")) (subpath "/opt/homebrew") (subpath "/usr/local"))'
/usr/bin/sandbox-exec -D "SDK_PATH=$qt" -p "$policy" "$exe" --measure-startup | grep -Fx PICKER_READY
/usr/bin/sandbox-exec -D "SDK_PATH=$qt" -p "$policy" "$exe" --verify-sample | tee "$stage/smoke.log"
grep -qFx SAMPLE_OK "$stage/smoke.log"
/usr/bin/sandbox-exec -D "SDK_PATH=$qt" -p "$policy" "$exe" --verify-example | tee "$stage/example.log"
grep -qFx EXAMPLE_OK "$stage/example.log"
mv -n "$app" "$destination"
test ! -e "$app"
echo "Verified local bundle at $destination"

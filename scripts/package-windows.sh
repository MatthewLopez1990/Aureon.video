#!/bin/bash
# Assemble the x64 Qt LLVM-MinGW build on the cross-build host. No registry changes.
set -euo pipefail
cd "$(dirname "$0")/.."
tools="${TOOLS:-$HOME/Library/Caches/video.aureon.build}"
WINQT="${WINQT:-$tools/Qt/6.10.2/llvm-mingw_64}"
MINGW="${MINGW:-$tools/llvm-mingw-20261215-ucrt-macos-universal}"
WIN_FFMPEG="${WIN_FFMPEG:-$tools/ff-win}"
target="${1:-output/Windows/Aureon.video}"
build="${BUILD_DIR:-build-win}"
if [[ -e "$target" || -L "$target" ]]; then echo 'Choose a new output directory.' >&2; exit 1; fi
mkdir -p "$(dirname "$target")"
stage="$(mktemp -d "$(dirname "$target")/aureon-win.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
app="$stage/Aureon.video"
mkdir "$app"
cp "$build/Aureon.video.exe" "$WIN_FFMPEG"/{ffmpeg,ffprobe}.exe "$app/"
# A separate launcher lets a machine without a working graphics driver open the editor.
# Keep these settings local to this invocation, including when the paths contain spaces.
printf '%s\r\n' '@echo off' 'setlocal' 'set "QT_QUICK_BACKEND=software"' 'set "QSG_RENDER_LOOP=basic"' \
    '"%~dp0Aureon.video.exe" %*' 'exit /b %errorlevel%' >"$app/Launch with software rendering.cmd"
cp -R "$build/fixtures" "$app/"
mkdir "$app/Notices"
cp LICENSE THIRD_PARTY_NOTICES.md docs/notices/common/* docs/notices/windows/* "$app/Notices/"
if [[ -f docs/DEPENDENCIES.md ]]; then cp docs/DEPENDENCIES.md "$app/Notices/"; fi
cat >"$app/qt.conf" <<'CONFIG'
[Paths]
Plugins = plugins
QmlImports = qml
CONFIG
for name in platforms/qwindows platforms/qoffscreen imageformats/qjpeg imageformats/qsvg imageformats/qwebp \
            imageformats/qico tls/qschannelbackend multimedia/windowsmediaplugin; do
    mkdir -p "$app/plugins/${name%/*}"
    cp "$WINQT/plugins/$name.dll" "$app/plugins/$name.dll"
done
# The Basic style is selected in Window.cpp. Copy module resources and runtime plugins only.
for mod in QtCore QtQml QtQml/Models QtQml/WorkerScript QtQuick QtQuick/Window QtQuick/Layouts \
           QtQuick/Shapes QtQuick/Effects QtQuick/Templates QtQuick/Controls QtQuick/Controls/impl \
           QtQuick/Controls/Basic QtQuick/Controls/Basic/impl QtQuick/Dialogs QtQuick/Dialogs/quickimpl \
           Qt/labs/folderlistmodel; do
    mkdir -p "$app/qml/$mod"
    for file in "$WINQT/qml/$mod/"{qmldir,*.dll,*.qml,*.js}; do
        if [[ -f "$file" ]]; then cp "$file" "$app/qml/$mod/"; fi
    done
done
python3 - "$app" "$WINQT" "$MINGW" <<'PY'
from pathlib import Path
from shutil import copy2
from subprocess import check_output
from sys import argv
import re
target, qt, llvm = map(Path,argv[1:])
lookup = {p.name.lower():p for folder in [qt/"bin",llvm/"x86_64-w64-mingw32/bin"] for p in folder.glob("*.dll")}
remaining = [*target.rglob("*.dll"),target/"Aureon.video.exe"]
while remaining:
    current = remaining.pop()
    report = check_output([llvm/"bin/llvm-objdump","-p",current],text=True,errors="replace")
    for name in re.findall(r"DLL Name: +(\S+)",report):
        lib = lookup.get(name.lower())
        if not lib:
            if name.lower().startswith("qt6"):
                raise RuntimeError(f"Missing Qt dependency {name}")
            continue
        dst = target/lib.name
        if not dst.exists():
            copy2(lib,dst)
            remaining.append(dst)
PY
mv -n "$app" "$target"
test ! -e "$app"
echo "Assembled Windows x64 application at $target"

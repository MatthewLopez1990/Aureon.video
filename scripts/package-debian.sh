#!/bin/bash
# Local Debian 13 package. Use the distribution's dynamic Qt and media dependencies.
set -euo pipefail
umask 022
cd "$(dirname "$0")/.."
build="${BUILD_DIR:-build}"
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
arch="$(dpkg --print-architecture)"
target="${1:-$PWD/output/aureon-video_${version}_${arch}.deb}"
test -n "$version"
if [[ -e "$target" || -L "$target" ]]; then echo 'Choose a new output name.' >&2; exit 1; fi
mkdir -p "$(dirname "$target")"
work="$(mktemp -d "$(dirname "$target")/aureon-deb.XXXXXX")"
trap 'rm -rf "$work"' EXIT
work="$(cd "$work" && pwd)"
root="$work/root"
DESTDIR="$root" cmake --install "$build" --prefix /usr --strip --component Unspecified --config Release --verbose >"$work/safety.log" 2>&1
mkdir -p "$root/DEBIAN" "$root/usr/bin" "$root/usr/share/doc/aureon-video"
cp LICENSE "$root/usr/share/doc/aureon-video/copyright"
ln -s ../libexec/aureon-video/Aureon.video "$root/usr/bin/aureon-video"
test -x "$root/usr/bin/aureon-video"
for doc in docs/DEPENDENCIES.md docs/GETTING-STARTED.md; do
    if [[ -f "$doc" ]]; then cp "$doc" "$root/usr/share/doc/aureon-video/"; fi
done
cat >"$root/DEBIAN/control" <<CONTROL
Package: aureon-video
Version: $version
Architecture: $arch
Section: video
Priority: optional
Maintainer: Local development build <noreply@localhost>
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Depends: libc6, libstdc++6, libgcc-s1, libsqlite3-0 (>= 3.37), ffmpeg (>= 7), libqt6core6t64 (>= 6.8), libqt6gui6, libqt6network6, libqt6multimedia6, libqt6qml6, libqt6quick6, libqt6quickcontrols2-6, libqt6svg6, qt6-qpa-plugins, qt6-image-formats-plugins, qml6-module-qtcore, qml6-module-qtqml, qml6-module-qtqml-workerscript, qml6-module-qtqml-models, qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-templates, qml6-module-qtquick-layouts, qml6-module-qtquick-window, qml6-module-qtquick-dialogs, qml6-module-qtquick-effects, qml6-module-qtquick-shapes, qml6-module-qt-labs-folderlistmodel, fonts-dejavu-core
Recommends: libsecret-tools, qt6-wayland
Description: Aureon.video desktop video editor
 Plan and edit a film, compare takes and mix audio offline.
 This package is a local development build.
CONTROL
dpkg-deb --root-owner-group --build "$root" "$work/app.deb"
mv -n "$work/app.deb" "$target"
test ! -e "$work/app.deb"
dpkg-deb --info "$target"

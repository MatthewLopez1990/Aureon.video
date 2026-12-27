#!/bin/bash
# Build both Mac slices without relying on the CPU or deployment target of the host compiler.
set -euo pipefail
cd "$(dirname "$0")/../.."
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
export QT_ROOT="${QT_ROOT:-$PWD/build-tools/Qt/6.10.2/macos}"
build="${BUILD_DIR:-$PWD/build-universal}"
mkdir -p "$build"
build="$(cd "$build" && pwd)"
export MACOSX_DEPLOYMENT_TARGET=13.0
scripts/sqlite-mac.sh
sqlite="$PWD/.deps/sqlite/sqlite-amalgamation-3550000"
for arch in arm64 x86_64; do
    clang -O2 -fvisibility=hidden -DSQLITE_OMIT_LOAD_EXTENSION -arch "$arch" -c "$sqlite/sqlite3.c" -o "$build/sqlite-$arch.o"
    /usr/bin/libtool -static -o "$build/libsqlite-$arch.a" "$build/sqlite-$arch.o"
done
lipo -create "$build/libsqlite-arm64.a" "$build/libsqlite-x86_64.a" -output "$build/libsqlite3.a"
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES='arm64;x86_64' -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
    -DCMAKE_PREFIX_PATH="$QT_ROOT" -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$PWD=." \
    -DSQLite3_INCLUDE_DIR="$sqlite" -DSQLite3_LIBRARY="$build/libsqlite3.a" "$@" \
    -DAUREON_MANUAL_MEDIA_CHECK=OFF
cmake --build "$build" -j"${JOBS:-5}" --target Aureon

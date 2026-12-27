#!/bin/bash
# Local toolchain. Only the explicit --setup options fetch anything.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
export QT_ROOT="${QT_ROOT:-$PWD/build-tools/Qt/6.10.2/macos}"
case "${1:-}" in
--setup|--setup-mlt)
    mkdir -p .deps
    scripts/sqlite-mac.sh --setup
    if [[ ! -e .deps/venv/bin/activate ]]; then uv venv --python "$(command -v python3)" .deps/venv; fi
    uv pip install --python .deps/venv/bin/python cmake==4.2.3 ninja==1.13.2 aqtinstall==3.3.0 clang-format==23.1.8
    if [[ ! -e "$QT_ROOT/lib/cmake/Qt6Multimedia/Qt6MultimediaConfig.cmake" || ! -x "$QT_ROOT/bin/qmllint" ]]; then
        aqt install-qt mac desktop 6.10.2 clang_64 -O "$PWD/build-tools/Qt" -m qtmultimedia qtshadertools \
            --archives qtbase qtdeclarative qtsvg qttools
    fi
    if [[ ! -e "$QT_ROOT/plugins/imageformats/libqwebp.dylib" ]]; then
        aqt install-qt mac desktop 6.10.2 clang_64 -O "$PWD/build-tools/Qt" -m qtimageformats --archives qtimageformats
    fi
    if [[ "$1" == --setup-mlt ]]; then
        version=7.42.0
        source=".deps/mlt-$version"
        if [[ ! -f "$source.tar.gz" ]]; then
            curl -fLsS --retry 2 "https://github.com/mltframework/mlt/releases/download/v$version/mlt-$version.tar.gz" -o "$source.tar.gz"
        fi
        echo "8800e343f43aaa885bd5d9d23553030fa220aa3e2f0c94d9fd6a936d41638cdd  $source.tar.gz" | shasum -a 256 -c -
        tar -xf "$source.tar.gz" -C .deps
        flags=()
        while read -r module; do flags+=("-D$module=OFF"); done < <(
            sed -nE 's/^option\((MOD_[^ ]+) .*/\1/p' "$source/CMakeLists.txt" | grep -v MOD_AVFORMAT)
        CMAKE_PREFIX_PATH="$(pkg-config --variable=prefix libavformat)" cmake --fresh -G Ninja \
            -S "$source" -B .deps/build-mlt -DCMAKE_INSTALL_PREFIX="$PWD/.deps/mlt" \
            -DCMAKE_BUILD_TYPE=Release -DRELOCATABLE=OFF -DCLANG_FORMAT=OFF -DUSE_AVDEVICE=OFF "${flags[@]}"
        cmake --build .deps/build-mlt --target install -j6
    fi
    exit 0 ;;
esac
for command in cmake ninja ffmpeg ffprobe swiftc; do
    command -v "$command" >/dev/null || { echo "Missing $command. See README.md for prerequisites."; exit 1; }
done
test -d "$QT_ROOT/lib/cmake/Qt6" || { echo 'Set QT_ROOT or run scripts/build-mac.sh --setup first.'; exit 1; }
if [[ "${1:-}" == --check ]]; then
    cmake --version
    "$QT_ROOT/bin/qmake" -query QT_VERSION
    ffmpeg -version | sed -n '1p'
    exit 0
fi
scripts/sqlite-mac.sh
build_dir="${BUILD_DIR:-build}"
cmake -S . -B "$build_dir" -G Ninja -DCMAKE_PREFIX_PATH="$QT_ROOT" -DCMAKE_BUILD_TYPE=Release \
    -DSQLite3_INCLUDE_DIR="$PWD/.deps/sqlite/sqlite-amalgamation-3550000" \
    -DSQLite3_LIBRARY="$PWD/.deps/sqlite/libsqlite3.a" "$@"
cmake --build "$build_dir" -j6

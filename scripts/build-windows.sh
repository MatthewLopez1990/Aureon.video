#!/bin/bash
# Cross-build x64 from Apple silicon using Qt's matching host tools and our native fixtures.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
tools="${TOOLS:-$HOME/Library/Caches/video.aureon.build}"
qt="${QT_ROOT:-$PWD/build-tools/Qt/6.10.2/macos}"
winqt="${WINQT:-$tools/Qt/6.10.2/llvm-mingw_64}"
mingw="${MINGW:-$tools/llvm-mingw-20261215-ucrt-macos-universal}"
sqlite="${SQLITE:-$tools/sqlite-amalgamation-3550000}"
if [[ "${1:-}" == --setup ]]; then
    mkdir -p "$tools"
    cd "$tools"
    if [[ ! -f "$winqt/bin/Qt6Multimedia.dll" ]]; then
        aqt install-qt windows desktop 6.10.2 win64_llvm_mingw -O "$tools/Qt" \
            -m qtmultimedia qtshadertools qtimageformats --archives qtbase qtdeclarative qtsvg qttools
    fi
    curl -fLsS --retry 3 https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-macos-universal.tar.xz -o llvm.tar.xz
    echo 'b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c  llvm.tar.xz' | shasum -a256 -c -
    tar xf llvm.tar.xz
    curl -fLsS --retry 3 https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip -o sqlite.zip
    openssl dgst -sha3-256 sqlite.zip | grep -q 'd1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214$'
    unzip -qo sqlite.zip
    exit 0
fi
build="${BUILD_DIR:-build-win}"
export PATH="$mingw/bin:$PATH"
if [[ ! -e "$sqlite/libsqlite3.a" || "$sqlite/sqlite3.c" -nt "$sqlite/libsqlite3.a" ]]; then
    x86_64-w64-mingw32-clang -O2 -DSQLITE_OMIT_LOAD_EXTENSION -c "$sqlite/sqlite3.c" -o "$sqlite/sqlite3.o"
    x86_64-w64-mingw32-ar rcs "$sqlite/libsqlite3.a" "$sqlite/sqlite3.o"
fi
cmake -G Ninja -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_CXX_COMPILER="$mingw/bin/x86_64-w64-mingw32-clang++" \
    -DCMAKE_RC_COMPILER="$mingw/bin/x86_64-w64-mingw32-windres" \
    -DCMAKE_FIND_ROOT_PATH="$winqt;$mingw/x86_64-w64-mingw32" -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
    -DCMAKE_PREFIX_PATH="$winqt" -DQT_HOST_PATH="$qt" -DQt6_DIR="$winqt/lib/cmake/Qt6" \
    -DSQLite3_INCLUDE_DIR="$sqlite" -DSQLite3_LIBRARY="$sqlite/libsqlite3.a" \
    -DAUREON_PREBUILT_FIXTURES="${FIXTURES:-$PWD/build/fixtures}"
cmake --build "$build" -j5 --target Aureon edit_tests precision_tests project_tests revision_tests \
    jobs_tests adapter_tests assistant_tests board_tests offline_history_tests move_check guided_window

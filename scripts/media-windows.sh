#!/bin/bash
# Requires LLVM-MinGW from build-windows.sh --setup, plus NASM and pkg-config on the host.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/media-options.sh
tools="${TOOLS:-$HOME/Library/Caches/video.aureon.build}"
mingw="${MINGW:-$tools/llvm-mingw-20261215-ucrt-macos-universal}"
export PATH="$mingw/bin:/opt/homebrew/bin:$PATH"
for tool in nasm pkg-config x86_64-w64-mingw32-clang; do command -v "$tool" >/dev/null; done
cd "$tools"
prefix="$tools/codec-win"
revision=b35605ace3ddf7c1a5d67a2eb553f034aef41d55
fetch_aureon_ffmpeg
if [[ ! -e x264-src.tar.gz ]]; then
    curl -fLsS --retry 3 "https://code.videolan.org/videolan/x264/-/archive/$revision/x264-$revision.tar.gz" -o x264-src.tar.gz
fi
echo 'cd71a7515b0e9a012e1ac9b1f8415bebcaf6fc97d4db32286642ac4c0fbe24f9  x264-src.tar.gz' | shasum -a256 -c -
tar xf x264-src.tar.gz
if [[ ! -e zlib-1.4.tar.xz ]]; then
    curl -fLsS --retry 3 https://zlib.net/zlib-1.4.tar.xz -o zlib-1.4.tar.xz
fi
echo '4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c  zlib-1.4.tar.xz' | shasum -a256 -c -
tar xf zlib-1.4.tar.xz
(
    cd "x264-$revision"
    ./configure --prefix="$prefix" --host=x86_64-w64-mingw32 --cross-prefix=x86_64-w64-mingw32- \
        --enable-static --disable-cli --disable-opencl --disable-lavf --disable-swscale --disable-ffms --disable-gpac --disable-lsmash
    make -j5
    make install
)
(
    cd zlib-1.4
    CHOST=x86_64-w64-mingw32 CC=x86_64-w64-mingw32-clang AR=x86_64-w64-mingw32-ar \
        RANLIB=x86_64-w64-mingw32-ranlib ./configure --prefix="$prefix" --static
    make -j4 libz.a
    make install
)
mkdir -p ff-win
tar -xf ffmpeg-9.1.tar.xz -C ff-win --strip-components=1
cd ff-win
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig" PKG_CONFIG_PATH=
./configure --prefix="$tools/win-ffmpeg" --enable-cross-compile --target-os=mingw32 --arch=x86_64 \
    --cross-prefix=x86_64-w64-mingw32- --cc=x86_64-w64-mingw32-clang --cxx=x86_64-w64-mingw32-clang++ \
    --host-cc=/usr/bin/clang --host-ld=/usr/bin/clang --pkg-config=pkg-config \
    --extra-cflags="-I$prefix/include" --extra-ldflags="-L$prefix/lib" "${media_options[@]}"
make -j6 ffmpeg.exe ffprobe.exe

#!/bin/bash
# Build the sandbox-tested local media executables. Only file and pipe protocols are compiled.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/media-options.sh
root="${MEDIA_BUILD_DIR:-$PWD/.deps/media}"
mkdir -p "$root"
root="$(cd "$root" && pwd)"
x264="${X264_ROOT:-$(brew --prefix x264)}"
test -f "$x264/lib/libx264.a"
mkdir -p "$root/codec/include" "$root/codec/lib/pkgconfig"
cd "$root"
fetch_aureon_ffmpeg
tar xf ffmpeg-9.1.tar.xz
cp "$x264/lib/libx264.a" codec/lib/
cp "$x264"/include/x264*.h codec/include/
sed -e "s|^prefix=.*|prefix=$root/codec|" -e 's/ -DX264_API_IMPORTS//' \
    "$x264/lib/pkgconfig/x264.pc" >codec/lib/pkgconfig/x264.pc
export PKG_CONFIG_LIBDIR="$root/codec/lib/pkgconfig" PKG_CONFIG_PATH=
cd ffmpeg-9.1
./configure --prefix="$root/tools" --cc=clang "${media_options[@]}"
make -j6 ffmpeg ffprobe
otool -L ffmpeg ffprobe
./ffmpeg -hide_banner -protocols

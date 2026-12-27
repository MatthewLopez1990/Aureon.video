#!/bin/bash
# Universal local-only FFmpeg helpers built from the same sources as the release source bundle.
set -euo pipefail
cd "$(dirname "$0")/../.."
source scripts/media-options.sh
root="${MEDIA_BUILD_DIR:-$PWD/.deps/universal-media}"
mkdir -p "$root"
cd "$root"
root="$PWD"
command -v nasm >/dev/null || { echo "Install NASM for Intel assembly support." >&2; exit 1; }
fetch_aureon_ffmpeg
revision=b35605ace3ddf7c1a5d67a2eb553f034aef41d55
if [[ ! -e x264-src.tar.gz ]]; then
    curl -fLsS --retry 3 "https://code.videolan.org/videolan/x264/-/archive/$revision/x264-$revision.tar.gz" -o x264-src.tar.gz
fi
echo 'cd71a7515b0e9a012e1ac9b1f8415bebcaf6fc97d4db32286642ac4c0fbe24f9  x264-src.tar.gz' | shasum -a256 -c -
export MACOSX_DEPLOYMENT_TARGET=13.0
work="$(mktemp -d /private/tmp/aureon-media.XXXXXXXX)"
trap 'rm -rf "$work"' EXIT
build_slice() (
    local target=$1 cpu=$2 prefix="$work/$1/codec"
    local flags="-arch $target -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
    mkdir -p "$work/$target"
    cd "$work/$target"
    tar xf "$root/x264-src.tar.gz"
    cd "x264-$revision"
    CC=clang CFLAGS="$flags" LDFLAGS="$flags" ./configure --prefix="$prefix" --host="$cpu-apple-darwin" \
        --enable-static --disable-cli --disable-opencl --disable-swscale --disable-lavf --disable-ffms --disable-gpac --disable-lsmash
    make -j"${JOBS:-5}"
    make install
    cd ..
    tar xf "$root/ffmpeg-9.1.tar.xz"
    cd ffmpeg-9.1
    export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig" PKG_CONFIG_PATH=
    ./configure --prefix=/usr/local --enable-cross-compile --target-os=darwin --arch="$cpu" --cc=clang --host-cc=clang \
        --extra-cflags="$flags" --extra-ldflags="$flags" "${media_options[@]}"
    make -j"${JOBS:-5}" ffmpeg ffprobe
    lipo -verify_arch "$target" ffmpeg
    lipo -verify_arch "$target" ffprobe
)
build_slice arm64 aarch64
build_slice x86_64 x86_64
for tool in ffmpeg ffprobe; do
    lipo -create "$work/arm64/ffmpeg-9.1/$tool" "$work/x86_64/ffmpeg-9.1/$tool" -output "$root/$tool"
    codesign --force --sign - --timestamp=none "$root/$tool"
    for arch in arm64 x86_64; do lipo -verify_arch "$arch" "$root/$tool"; done
    otool -L "$root/$tool"
done
"$root/ffmpeg" -hide_banner -protocols

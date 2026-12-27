# Shared FFmpeg 9.1 capabilities. Input paths and demuxers are also constrained in media/Process.cpp.
media_options=(
    --disable-autodetect --disable-shared --enable-static --disable-network --disable-doc --disable-debug
    --disable-ffplay --disable-devices --disable-protocols --enable-protocol=file,pipe --enable-zlib
    --enable-gpl --enable-libx264 --disable-encoders
    --enable-encoder=libx264,mjpeg,aac,pcm_s16le,rawvideo,wrapped_avframe,png
    --disable-muxers --enable-muxer=mp4,mov,mjpeg,pcm_s16le,rawvideo,null,image2,wav
    --disable-demuxers --enable-demuxer=mov,avi,mxf,mpegts,matroska,wav,mp3,flac,ogg,aac,rawvideo,pcm_s16le,mjpeg,image2
    --pkg-config-flags=--static
)
# Older cached tools still run, but reject camera formats that the editor offers to open.
check_media_tool() {
    local built option
    built="$("$1" -hide_banner -buildconf 2>/dev/null | tr -d "' ")"
    for option in "${media_options[@]}"; do
        grep -Fxq -- "$option" <<<"$built" || {
            echo "${1##*/} was built without $option. Rebuild the media tools." >&2
            return 1
        }
    done
}
fetch_aureon_ffmpeg() {
    local file=ffmpeg-9.1.tar.xz
    if [[ ! -f "$file" ]]; then
        curl -fLsS --retry 3 "https://ffmpeg.org/releases/$file" -o "$file"
    fi
    # Archive verified against the FFmpeg project's signed release.
    echo "1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433  $file" | shasum -a 256 -c -
}

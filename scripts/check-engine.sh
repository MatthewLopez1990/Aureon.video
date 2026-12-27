#!/bin/bash
# Reproduce the media choice under the same network restrictions as the editor.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ "${1:-}" != --offline ]]; then
    exec /usr/bin/sandbox-exec -p '(version 1) (allow default) (deny network*)' "$PWD/scripts/check-engine.sh" --offline "$@"
fi
build="$(cd "${2:-build}" && pwd)"
melt="$PWD/.deps/mlt/bin/melt"
source="$build/fixtures/Golden Hour.mov"
test -f "$source" && test -x "$melt" || { echo "Build the fixture and run scripts/build-mac.sh --setup-mlt."; exit 1; }
work="$(mktemp -d "$build/trial.XXXXXX")"
trap 'rm -rf "$work"' EXIT
render_mlt() {
    "$melt" -silent -profile atsc_720p_24 "avformat:$1" in="$2" out="$3" -consumer "avformat:$4" \
        f=mov vcodec=libx264 crf=15 preset=veryfast pix_fmt=yuv420p acodec=pcm_s16le ar=48000 channels=2 \
        real_time=-1 colorspace=709 color_primaries=bt709 color_trc=bt709 color_range=tv terminate_on_pause=1
}
"$melt" -version
render_mlt "$source" 0 191 "$work/first.mov"
"$build/verify_movie" "$work/first.mov" 0 192
render_mlt "$source" 25 198 "$work/mid.mov"
"$build/verify_movie" "$work/mid.mov" 25 174
ffmpeg -v error -nostdin -i "$source" -vf 'select=not(eq(mod(n\,3)\,1)*lt(n\,120))' -fps_mode vfr \
    -c:v libx264 -crf 13 -preset veryfast -c:a copy "$work/vfr.mov"
render_mlt "$work/vfr.mov" 0 191 "$work/mlt-vfr.mov"
echo "MLT variable timestamps, expected to expose the early-frame difference"
if ! result="$("$build/verify_movie" "$work/mlt-vfr.mov" 0 192 --vfr)"; then
    [[ "$result" == *'Frame ID mismatches ='* ]] || { echo "$result"; exit 1; }
fi
echo "$result"
echo "FFmpeg variable timestamps"
ffmpeg -v error -nostdin -i "$work/vfr.mov" \
    -vf 'setpts=PTS-STARTPTS,fps=24/1:start_time=0:round=up,trim=end_frame=192,setpts=PTS-STARTPTS' \
    -af 'atrim=end_sample=384000' -c:v libx264 -crf 15 -preset veryfast -c:a pcm_s16le "$work/ffmpeg.mov"
"$build/verify_movie" "$work/ffmpeg.mov" 0 192 --vfr

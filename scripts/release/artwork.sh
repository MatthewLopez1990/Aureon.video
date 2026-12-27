#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
build="${BUILD_DIR:-build-universal}"
out="${1:?Pass a new artwork directory}"
mkdir -p "$(dirname "$out")"
mkdir "$out"
cmake --build "$build" --target install_artwork
QT_QPA_PLATFORM=offscreen "$build/install_artwork" apps/desktop/platform/aureon-logo.png \
    apps/desktop/platform/aureon-video.png "$out"
ffmpeg -v error -nostdin -n -framerate 20 -i "$out/frames/%03d.png" \
    -filter_complex '[0:v]split[a][b];[a]palettegen=stats_mode=full[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle' \
    -loop 0 "$out/install.gif"
tests/release/check-artwork.sh "$out"

#!/bin/bash
set -euo pipefail
root="${1:?Pass an artwork output directory}"
dimensions() {
    ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=width,height,nb_read_frames \
        -of csv=p=0 "$1"
}
test "$(dimensions "$root/background.png")" = "680,410,1"
test "$(dimensions "$root/background@2x.png")" = "1360,820,1"
test "$(dimensions "$root/install.gif")" = "680,410,80"
# Confirm that the GIF includes a visible moving sequence and loops.
test "$(ffmpeg -v error -i "$root/install.gif" -f framemd5 - | awk -F', ' '!/^#/ {print $NF}' | sort -u | wc -l)" -gt 40
LC_ALL=C grep -qa NETSCAPE2.0 "$root/install.gif"
test "$(stat -f %z "$root/install.gif")" -lt 2000000
echo 'Validated two Finder resolutions and a looping 80-frame installation guide.'

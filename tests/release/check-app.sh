#!/bin/bash
# Check an isolated application, then run the editor and media probes offline.
set -euo pipefail
app="${1:?Pass the Aureon.video.app bundle}"
plist="$app/Contents/Info.plist"
version="${2:?Pass an expected version}"
fail_release() { echo "App check failed. $*" >&2; exit 1; }
case "$#:${3:-}" in
    2:) distribution=no ;;
    3:--distribution)
        source "$(dirname "$0")/../../scripts/release/apple.sh"
        check_distribution_signature "$app"
        /usr/bin/syspolicy_check distribution "$app"
        /usr/sbin/spctl --assess --type execute --verbose=2 "$app"
        distribution=yes
        ;;
    *) fail_release 'Usage: check-app.sh APP VERSION [--distribution]' ;;
esac
[[ -f "$plist" ]] || fail_release "Missing app metadata."
[[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$plist")" == "$version" ]] || fail_release "Wrong version."
[[ "$(/usr/libexec/PlistBuddy -c 'Print LSMinimumSystemVersion' "$plist")" == "13.0" ]] || fail_release "Expected a macOS 13.0 deployment target."
for key in NSMicrophoneUsageDescription NSSpeechRecognitionUsageDescription; do
    [[ -n "$(/usr/bin/plutil -extract "$key" raw -o - "$plist" 2>/dev/null)" ]] || fail_release "Missing $key."
done
for slice in arm64 x86_64; do
    /usr/bin/codesign -d --arch "$slice" --entitlements - --xml "$app" 2>/dev/null |
        /usr/bin/plutil -convert json -o - - |
        grep -Fxq '{"com.apple.security.device.audio-input":true}' || fail_release "Expected only audio input for dictation on $slice."
done
for file in Aureon.video LocalWriter LocalIllustrator LocalListener ffmpeg ffprobe; do
    test -x "$app/Contents/MacOS/$file" || fail_release "$file must be executable."
done
source "$(dirname "$0")/../../scripts/media-options.sh"
for tool in ffmpeg ffprobe; do
    check_media_tool "$app/Contents/MacOS/$tool" || fail_release "$tool cannot open every supported format."
done
for item in Aureon.icns Notices/LICENSE Notices/THIRD_PARTY_NOTICES.md Notices/Qt-runtime.tsv \
        Notices/Qt-third-party.txt Notices/GPL-2.0.txt Notices/LGPL-3.0-only.txt Notices/GPL-3.0-only.txt; do
    test -s "$app/Contents/Resources/$item" || fail_release "$item is missing."
done
cmp LICENSE "$app/Contents/Resources/Notices/LICENSE"
cmp docs/notices/macOS/Qt-runtime.tsv "$app/Contents/Resources/Notices/Qt-runtime.tsv"
codesign --verify --deep --strict --verbose=1 "$app"
python3 - "$app" "$distribution" <<'PY'
from pathlib import Path
from subprocess import check_output, run, STDOUT
import re, stat, sys
app = Path(sys.argv[1]).resolve()
if b"--verify-connected-media" in (app/"Contents/MacOS/Aureon.video").read_bytes():
    raise SystemExit("A manual provider test was included in a release build.")
def check_access(item):
    mode=item.stat().st_mode
    required=stat.S_IROTH
    if item.is_dir() or mode & stat.S_IXUSR:
        required |= stat.S_IXOTH
    if mode & required != required:
        raise SystemExit(f"Other Mac users cannot access {item.relative_to(app)}")

def signature_team(path,arch):
    meta=check_output(["codesign","--display","--arch",arch,"--verbose=4",path],text=True,stderr=STDOUT)
    team=re.search(r'^TeamIdentifier=([A-Z0-9]{10})$',meta,re.M)
    if not (team and "Authority=Developer ID Application: " in meta and "Timestamp=" in meta
            and re.search(r"^CodeDirectory .*\(.*\bruntime\b",meta,re.M)):
        raise SystemExit(f"Missing Developer ID, secure timestamp or hardened runtime for {path.name} ({arch})")
    return team[1]
team=signature_team(app,"arm64") if sys.argv[2]=="yes" else None
if team:
    check_access(app)
count = 0
for binary in (app/"Contents").rglob("*"):
    if binary.is_symlink():
        if not binary.exists() or not binary.resolve().is_relative_to(app):
            raise SystemExit(f"Bad bundle link {binary.name}")
        continue
    if team:
        check_access(binary)
    if not binary.is_file():
        continue
    with binary.open("rb") as f:
        if f.read(4).hex() not in ("feedfacf","cffaedfe","cafebabe","cafebabf"):
            continue
    count += 1
    if set(check_output(["lipo","-archs",binary],text=True).split()) != {"arm64","x86_64"}:
        raise SystemExit(f"Missing architecture in {binary.name}")
    if team and any(signature_team(binary,arch) != team for arch in ("arm64","x86_64")):
        raise SystemExit(f"Different developer team for {binary.name}")
    info=check_output(["vtool","-show-build",binary],text=True)
    minimums = re.findall(r"minos (\d+)\.(\d+)",info)
    if len(minimums)!=2 or any((int(a),int(b))>(13,0) for a,b in minimums):
        raise SystemExit(f"Unexpected deployment versions in {binary.name} {minimums}")
    for line in check_output(["otool","-arch","all","-L",binary],text=True).splitlines():
        if line.startswith("\t") and not line.strip().startswith(("/System/Library/","/usr/lib/","@rpath/","@executable_path/","@loader_path/")):
            raise SystemExit(f"Non-portable dependency in {binary.name}")
if count<10:
    raise SystemExit("Application libraries missing")
print(f"Checked {count} universal executables, libraries and plugins", flush=True)
policy = '(version 1) (allow default) (deny network*) (deny file-read* (subpath "/opt/homebrew") (subpath "/usr/local"))'
probes = {"verify-install-state":"INSTALLED_COPY", "measure-startup":"PICKER_READY",
          "verify-connections":"PANELS_OK", "verify-score":"SCORE_OK", "verify-voice":"VOICE_OK", "verify-music":"MUSIC_OK",
          "verify-sample":"SAMPLE_OK", "verify-example":"EXAMPLE_OK"}
ran = 0
for arch in ("arm64", "x86_64"):
    prefix = ["/usr/bin/arch","-"+arch]
    if run(prefix+["/usr/bin/true"],capture_output=True).returncode:
        print(f"No {arch} execution support on this machine")
        continue
    for probe, message in probes.items():
        command = ["/usr/bin/sandbox-exec","-p",policy] + prefix + [app/"Contents/MacOS/Aureon.video","--"+probe]
        result = check_output(command,text=True,timeout=120)
        if message not in result.splitlines():
            raise SystemExit(f"Unexpected {arch} result for {probe}")
        print(arch, message, flush=True)
    ran += 1
if not ran:
    raise SystemExit("This machine could not run either architecture.")
PY

#!/bin/bash
# Deny external networking. Only the mock OAuth test needs a localhost socket.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/.deps/venv/bin:/opt/homebrew/bin:$PATH"
if [[ "${1:-}" != --offline ]]; then
    if [[ "${1:-tests}" = tests ]]; then
        # The desktop OAuth callback binds an ephemeral port on 127.0.0.1.
        # The Google endpoints are simulated, and all non-loopback traffic stays blocked.
        policy='(version 1) (allow default) (deny network*) (allow network-bind (local ip "localhost:*")) (allow network-inbound (local ip "localhost:*")) (allow network-outbound (remote ip "localhost:*"))'
        /usr/bin/sandbox-exec -p "$policy" ctest --test-dir "${BUILD_DIR:-build}" \
            --no-tests=error -R '^youtube_publish$' --timeout 120 --output-on-failure
    fi
    exec /usr/bin/sandbox-exec -p '(version 1) (allow default) (deny network*)' "$PWD/scripts/test-mac.sh" --offline "$@"
fi
shift
build="$(cd "${BUILD_DIR:-build}" && pwd)"
python3 - <<'PY'
import socket
try:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
except PermissionError:
    print("macOS denied the loopback control as expected.")
else:
    raise SystemExit("Offline test precondition failed.")
PY
case "${1:-tests}" in
    tests)
        # Tests that need the desktop or sound device hold a lock, so the rest can run beside them.
        cmake --build "$build" --target aureon_ui_qmllint >"$build/qmllint.log" 2>&1 &
        lint=$!
        checks=0
        ctest --test-dir "$build" -E '^youtube_publish$' --timeout 120 --output-on-failure -j "${TEST_JOBS:-4}" || checks=$?
        wait "$lint" || { cat "$build/qmllint.log"; exit 1; }
        cat "$build/qmllint.log"
        exit "$checks"
        ;;
    demo)
        dest="${2:-$PWD/output/Demo}"
        mkdir -p "$(dirname "$dest")"
        "$build/window_tests" "$build/fixtures/Golden Hour.mov" "$build/screens" "$dest"
        ;;
    benchmark)
        executable="${2:-$build/Aureon.video.app/Contents/MacOS/Aureon.video}"
        "$build/launch_probe" "$executable" 30
        "$build/timeline_probe" "$build/fixtures/Golden Hour.mov"
        ;;
    *) echo "Usage: scripts/test-mac.sh [tests|demo [new-directory]|benchmark [app-executable]]"; exit 2;;
esac

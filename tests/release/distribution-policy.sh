#!/bin/bash
# Test without signing or submitting anything. An optional signed fixture also exercises Gatekeeper.
set -euo pipefail
cd "$(dirname "$0")/../.."
preview="${1:?Pass a local development DMG to ensure it cannot pass as a distribution build}"
version="${2:?Expected version}"
scratch="$(mktemp -d "${TMPDIR:-/tmp}/aureon-policy.XXXXXXXX")"
trap 'rm -rf "$scratch"' EXIT
expect_rejection() {
    local reason="$1"
    shift
    if "$@" >"$scratch/result" 2>&1; then
        echo "Incorrectly accepted a release that should have failed with $reason." >&2
        exit 1
    fi
    grep -Fq "$reason" "$scratch/result" || { cat "$scratch/result" >&2; exit 1; }
}
# Stop before any compilation, signing or submission, even if a development identity is present.
unset AUREON_DEVELOPER_ID AUREON_NOTARY_PROFILE AUREON_SIGNING_HELPER AUREON_SIGNING_KEYCHAIN
export MEDIA_BUILD_DIR="$scratch/absent"
expect_rejection 'Developer ID Application' scripts/release/prepare-mac.sh "$scratch/out" --distribution
export AUREON_DEVELOPER_ID='Apple Development: Example (XXXXXXXXXX)'
expect_rejection 'Developer ID Application' scripts/release/prepare-mac.sh "$scratch/out" --distribution
export AUREON_DEVELOPER_ID='Developer ID Application: Missing Test Identity (XXXXXXXXXX)'
expect_rejection 'AUREON_NOTARY_PROFILE' scripts/release/prepare-mac.sh "$scratch/out" --distribution
export AUREON_NOTARY_PROFILE='invalid-profile'
expect_rejection 'matching signing identity' scripts/release/prepare-mac.sh "$scratch/out" --distribution
export AUREON_SIGNING_HELPER="$scratch/no-signer"
expect_rejection 'signing helper' scripts/release/prepare-mac.sh "$scratch/out" --distribution
export AUREON_SIGNING_HELPER=/usr/bin/true
source scripts/release/apple.sh
expect_rejection 'Developer ID Application' sign_product dmg "$preview"
unset AUREON_SIGNING_HELPER
expect_rejection 'Usage' scripts/release/prepare-mac.sh "$scratch/out" --distributon
test ! -e "$scratch/out"
expect_rejection 'Developer ID Application' tests/release/check-dmg.sh "$preview" "$version" --distribution
expect_rejection 'Usage' tests/release/check-dmg.sh "$preview" "$version" --distributon
if [[ -n "${3:-}" ]]; then
    expect_rejection 'Developer ID Application' tests/release/check-app.sh "$3" "$version" --distribution
    expect_rejection 'Usage' tests/release/check-app.sh "$3" "$version" --distributon
fi
if [[ -n "${4:-}" ]]; then
    # The owner can still read this file, but an account that shares /Applications cannot.
    copy="$scratch/Aureon.video.app"
    fixture="Contents/Resources/fixtures/Rain/Wide.jpg"
    current="$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$4/Contents/Info.plist")"
    ditto "$4" "$copy"
    test ! "$copy/$fixture" -ef "$4/$fixture"
    chmod 0600 "$copy/$fixture"
    unset AUREON_DEVELOPER_ID
    expect_rejection "Other Mac users cannot access $fixture" tests/release/check-app.sh "$copy" "$current" --distribution
    echo 'Detected private content in a disposable signed application.'
fi
echo 'Rejected local-only builds, invalid flags and missing distribution credentials.'

#!/bin/bash
# Sourced by the explicit --distribution path. No key material belongs in the checkout.
require_developer_id() {
    if [[ "${AUREON_DEVELOPER_ID:-}" != "Developer ID Application: "?* ]]; then
        echo 'Set AUREON_DEVELOPER_ID to the full name of a Developer ID Application certificate.' >&2
        return 1
    fi
}

distribution_identity() {
    local matches
    require_developer_id || return 1
    set --
    if [[ -n "${AUREON_SIGNING_KEYCHAIN:-}" ]]; then
        set -- "$AUREON_SIGNING_KEYCHAIN"
    fi
    matches="$(/usr/bin/security find-identity -v -p codesigning "$@" |
        /usr/bin/awk -F '"' -v name="$AUREON_DEVELOPER_ID" '$2 == name {split($1, fields, " "); print fields[2]}')"
    if ! [[ "$matches" =~ ^[[:xdigit:]]{40}$ ]]; then
        echo 'Expected one matching signing identity and private key in Keychain.' >&2
        return 1
    fi
    printf '%s\n' "$matches"
}

distribution_preflight() {
    require_developer_id || return 1
    if [[ -z "${AUREON_NOTARY_PROFILE:-}" ]]; then
        echo 'Set AUREON_NOTARY_PROFILE to a saved notarytool Keychain profile.' >&2
        return 1
    fi
    if [[ -n "${AUREON_SIGNING_HELPER:-}" ]]; then
        if [[ "$AUREON_SIGNING_HELPER" != /* || ! -f "$AUREON_SIGNING_HELPER" || ! -x "$AUREON_SIGNING_HELPER" ]]; then
            echo 'Use an absolute path to a trusted executable signing helper.' >&2
            return 1
        fi
        "$AUREON_SIGNING_HELPER" check || return 1
    else
        distribution_identity >/dev/null || return 1
    fi
    /usr/bin/xcrun notarytool history --keychain-profile "$AUREON_NOTARY_PROFILE" --output-format json >/dev/null
}

sign_product() {
    local kind="$1" path="$2"
    case "$kind" in app|dmg) ;; *) echo 'Expected app or dmg.' >&2; return 2 ;; esac
    if [[ -n "${AUREON_SIGNING_HELPER:-}" ]]; then
        "$AUREON_SIGNING_HELPER" "$kind" "$path" || return 1
    else
        scripts/release/seal.sh "$path" --distribution || return 1
    fi
    verify_developer_signature "$path"
}

notarize_and_staple() {
    local upload="$1" product="$2" receipt="$3"
    /usr/bin/xcrun notarytool submit "$upload" --keychain-profile "$AUREON_NOTARY_PROFILE" \
        --wait --no-progress --output-format plist > "$receipt" || {
        echo "Notary submission failed. Review $receipt before retrying." >&2
        return 1
    }
    if [[ "$(/usr/bin/plutil -extract status raw -o - "$receipt")" != Accepted ]]; then
        echo "Apple has not accepted the submission. Review $receipt and the notary log." >&2
        return 1
    fi
    /usr/bin/xcrun stapler staple "$product"
    /usr/bin/xcrun stapler validate "$product"
}

verify_developer_signature() {
    local product="$1" details
    details="$(/usr/bin/codesign --display --verbose=4 "$product" 2>&1)" || details=''
    if ! grep -q '^Authority=Developer ID Application: ' <<<"$details"; then
        echo "A trusted Developer ID Application signature is required on ${product##*/}." >&2
        return 1
    fi
    if [[ -n "${AUREON_DEVELOPER_ID:-}" ]] && ! grep -Fxq "Authority=$AUREON_DEVELOPER_ID" <<<"$details"; then
        echo "Unexpected Developer ID Application signer for ${product##*/}." >&2
        return 1
    fi
    if ! grep -q '^Timestamp=' <<<"$details"; then
        echo 'A secure timestamp is required.' >&2
        return 1
    fi
    if [[ -d "$product" ]]; then
        grep -q '^CodeDirectory .*runtime' <<<"$details" || { echo 'Hardened runtime is required.' >&2; return 1; }
        /usr/bin/codesign --verify --all-architectures --deep --strict --verbose=1 "$product"
    else
        /usr/bin/codesign --verify --strict --verbose=1 "$product"
    fi
}

check_distribution_signature() {
    local product="$1"
    verify_developer_signature "$product" || return 1
    /usr/bin/xcrun stapler validate "$product"
}

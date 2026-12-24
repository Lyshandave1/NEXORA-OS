#!/usr/bin/env bash
# Fetch and SHA-256 verify the pinned TweetNaCl reference source (Phase 4).
# The source lands only in the WSL build cache and is never committed or
# shipped in the ISO. TweetNaCl is public domain; it provides Ed25519
# signature verification (no custom cryptography).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command curl
require_command sha256sum

dir="$NEXORA_TWEETNACL_DIR"
mkdir -p -- "$dir"

verify_one() {
    local url="$1" expected="$2" name="$3" target

    target="$dir/$name"
    if [[ -s "$target" ]] && printf '%s  %s\n' "$expected" "$target" | sha256sum -c - >/dev/null 2>&1; then
        return 0
    fi
    log "Downloading pinned TweetNaCl $NEXORA_TWEETNACL_VERSION ($name)"
    curl -fsSL --retry 3 --retry-delay 2 -o "$target.tmp" -- "$url" \
        || die "failed to download $url"
    if ! printf '%s  %s\n' "$expected" "$target.tmp" | sha256sum -c - >/dev/null 2>&1; then
        rm -f -- "$target.tmp"
        die "TweetNaCl $name SHA-256 mismatch (expected $expected)"
    fi
    mv -- "$target.tmp" "$target"
}

verify_one "$NEXORA_TWEETNACL_URL_C" "$NEXORA_TWEETNACL_SHA256_C" tweetnacl.c
verify_one "$NEXORA_TWEETNACL_URL_H" "$NEXORA_TWEETNACL_SHA256_H" tweetnacl.h
log "TweetNaCl $NEXORA_TWEETNACL_VERSION source verified: $dir"

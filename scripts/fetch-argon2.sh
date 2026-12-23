#!/usr/bin/env bash
# Download, verify and extract the pinned PHC Argon2 reference implementation
# into the WSL build cache. Third-party build input only; NEXORA links it as
# a vetted standard primitive instead of implementing cryptography itself.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

# shellcheck source=../third_party/argon2.lock
source "$REPO_ROOT/third_party/argon2.lock"

require_command curl
require_command sha256sum
require_command tar

download_dir="$BUILD_DIR/downloads"
third_party_dir="$BUILD_DIR/third_party"
tarball="$download_dir/$NEXORA_ARGON2_TARBALL"
src_dir="$third_party_dir/phc-winner-argon2-$NEXORA_ARGON2_VERSION"
stamp="$src_dir/.nexora-extracted"

mkdir -p "$download_dir" "$third_party_dir"

if [[ -f "$stamp" && -d "$src_dir" ]]; then
    log "Argon2 $NEXORA_ARGON2_VERSION source already extracted: $src_dir"
    exit 0
fi

verify_tarball() {
    local file="${1:-$tarball}"
    [[ -f "$file" ]] || return 1
    local actual
    actual="$(sha256sum -- "$file" | awk '{print $1}')"
    [[ "$actual" == "$NEXORA_ARGON2_SHA256" ]]
}

if verify_tarball "$tarball"; then
    log "Using verified Argon2 tarball: $tarball"
else
    if [[ -f "$tarball" ]]; then
        log "Existing Argon2 tarball failed checksum verification; re-downloading"
        rm -f -- "$tarball"
    fi
    log "Downloading Argon2 $NEXORA_ARGON2_VERSION reference source"
    require_command awk
    curl -fL --retry 3 --retry-delay 2 --connect-timeout 20 \
        --output "$tarball.part" "$NEXORA_ARGON2_URL"
    if ! verify_tarball "$tarball.part"; then
        actual="$(sha256sum -- "$tarball.part" | awk '{print $1}')"
        rm -f -- "$tarball.part"
        die "Argon2 tarball checksum mismatch: expected $NEXORA_ARGON2_SHA256, got $actual"
    fi
    mv -- "$tarball.part" "$tarball"
fi

log "Extracting Argon2 $NEXORA_ARGON2_VERSION"
rm -rf -- "$src_dir"
tar -xzf "$tarball" -C "$third_party_dir"
touch "$stamp"
log "Argon2 source ready: $src_dir"

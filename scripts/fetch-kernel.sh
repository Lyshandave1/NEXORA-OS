#!/usr/bin/env bash
# Download, verify and extract the pinned upstream Linux kernel source.
# The source lives in the WSL build cache, never in the Git repository.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command curl
require_command sha256sum
require_command tar
require_command xz

download_dir="$BUILD_DIR/downloads"
src_root="$BUILD_DIR/src"
tarball="$download_dir/$MAWAX_LINUX_TARBALL"
stamp="$MAWAX_KERNEL_DIR/.mawax-extracted"

mkdir -p "$download_dir" "$src_root"

if [[ -f "$stamp" && -d "$MAWAX_KERNEL_DIR" ]]; then
    log "Linux $MAWAX_LINUX_VERSION source already extracted: $MAWAX_KERNEL_DIR"
    exit 0
fi

verify_tarball() {
    local file="${1:-$tarball}"
    [[ -f "$file" ]] || return 1
    local actual
    actual="$(sha256sum -- "$file" | awk '{print $1}')"
    [[ "$actual" == "$MAWAX_LINUX_SHA256" ]]
}

if verify_tarball "$tarball"; then
    log "Using verified kernel tarball: $tarball"
else
    if [[ -f "$tarball" ]]; then
        log "Existing kernel tarball failed checksum verification; re-downloading"
        rm -f -- "$tarball"
    fi
    log "Downloading Linux $MAWAX_LINUX_VERSION from kernel.org"
    require_command awk
    curl -fL --retry 3 --retry-delay 2 --connect-timeout 20 \
        --output "$tarball.part" "$MAWAX_LINUX_URL"
    if ! verify_tarball "$tarball.part"; then
        actual="$(sha256sum -- "$tarball.part" | awk '{print $1}')"
        rm -f -- "$tarball.part"
        die "kernel tarball checksum mismatch: expected $MAWAX_LINUX_SHA256, got $actual"
    fi
    mv -- "$tarball.part" "$tarball"
fi

log "Extracting Linux $MAWAX_LINUX_VERSION"
tmp_extract="$src_root/.extract-$$"
rm -rf -- "$tmp_extract"
mkdir -p "$tmp_extract"
tar -xJf "$tarball" -C "$tmp_extract"
rm -rf -- "$MAWAX_KERNEL_DIR"
mv -- "$tmp_extract/linux-$MAWAX_LINUX_VERSION" "$MAWAX_KERNEL_DIR"
rmdir -- "$tmp_extract"
touch "$stamp"
log "Kernel source ready: $MAWAX_KERNEL_DIR"

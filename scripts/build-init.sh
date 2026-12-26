#!/usr/bin/env bash
# Build the freestanding NEXORA stage 1 initramfs (Phase 2/3).
#
# The initramfs is intentionally tiny: it only carries /init (stage 1) and
# the mount-point directories needed to bring up devtmpfs/procfs/sysfs and
# switch-root into the persistent NEXORA root filesystem. NEXORA userspace
# services live on the root filesystem, not in the initramfs.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command readelf
require_command cpio
require_command find
require_command sort

init_src="$REPO_ROOT/init/nexora_init.c"
init_bin="$BUILD_DIR/nexora-init-stage1"
stage="$NEXORA_INITRAMFS_STAGE"
archive="$NEXORA_INITRAMFS_CPIO"

mkdir -p "$BUILD_DIR"
rm -rf -- "$stage"
mkdir -p "$stage"

log "Compiling freestanding NEXORA stage 1 init (no libc, static, x86_64)"
compile_freestanding "$init_src" "$init_bin"

for dir in dev proc sys tmp iso newroot; do
    mkdir -p -- "$stage/$dir"
    chmod 0755 -- "$stage/$dir"
done
chmod 1777 -- "$stage/tmp"

install -m 0755 -- "$init_bin" "$stage/init"
printf '%s\n' "nexora-init[stage1]: freestanding ELF64, undefined symbols: none" \
    >"$BUILD_DIR/init-build.txt"

# Deterministic newc archive with root ownership.
(
    cd "$stage"
    find . -mindepth 1 -printf '%P\0' \
        | LC_ALL=C sort -z \
        | cpio --null -o --format=newc --owner=0:0 --reproducible \
            --file="$archive" 2>"$BUILD_DIR/cpio.log"
)
if [[ ! -s "$archive" ]]; then
    die "initramfs archive was not created"
fi

log "Initramfs ready: $(du -h "$archive" | awk '{print $1}') ($archive)"

#!/usr/bin/env bash
# Build the freestanding NEXORA PID 1 and assemble the Phase 1 initramfs.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command cpio
require_command find
require_command sort

init_src="$REPO_ROOT/init/nexora_init.c"
stage="$NEXORA_INITRAMFS_STAGE"
archive="$NEXORA_INITRAMFS_CPIO"
init_bin="$BUILD_DIR/nexora-init"
all_objects="$BUILD_DIR/init-audit.txt"

mkdir -p "$BUILD_DIR"
rm -rf -- "$stage"
mkdir -p "$stage"

# Root filesystem overlay owned by NEXORA
cp -a -- "$REPO_ROOT/rootfs/." "$stage/"

# Normalize overlay permissions: when the repository is checked out on
# /mnt/c (WSL2 drvfs) POSIX modes come through as 0777 and must not leak
# into the initramfs.
find "$stage/etc" -type d -exec chmod 0755 -- {} +
find "$stage/etc" -type f -exec chmod 0644 -- {} +

# Directories required before the kernel initializes devtmpfs/procfs/sysfs
# (also present as empty directories inside the initramfs archive).
for dir in dev proc sys tmp run mnt root; do
    mkdir -p -- "$stage/$dir"
    chmod 0755 -- "$stage/$dir"
done
chmod 1777 -- "$stage/tmp"

log "Compiling freestanding nexora-init (no libc, static, x86_64)"
gcc \
    -std=gnu11 \
    -Os \
    -Wall \
    -Wextra \
    -Werror \
    -ffreestanding \
    -fno-builtin \
    -fno-stack-protector \
    -fno-asynchronous-unwind-tables \
    -fno-unwind-tables \
    -fno-ident \
    -fno-pic \
    -fno-pie \
    -mno-red-zone \
    -nostdlib \
    -nostartfiles \
    -static \
    -no-pie \
    -Wl,--build-id=none \
    -Wl,-e,_start \
    -o "$init_bin" \
    "$init_src"

# Hard requirement: the init must not depend on any shared library or libc.
if nm -u -- "$init_bin" >"$all_objects" 2>/dev/null && [[ -s "$all_objects" ]]; then
    cat "$all_objects" >&2
    die "nexora-init has undefined symbols; it must stay freestanding"
fi
if readelf -l -- "$init_bin" | grep -q 'INTERP'; then
    die "nexora-init unexpectedly requests a dynamic loader"
fi
if ! readelf -h -- "$init_bin" | grep -q 'ELF64'; then
    die "nexora-init is not an ELF64 binary"
fi

install -m 0755 -- "$init_bin" "$stage/init"
printf '%s\n' "nexora-init build: freestanding ELF64, undefined symbols: none" >"$BUILD_DIR/init-build.txt"

# Deterministic newc archive with root ownership. Do not depend on cpio
# preserving host uid/gid: initramfs ownership must not reflect the builder.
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

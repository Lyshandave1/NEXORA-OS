#!/usr/bin/env bash
# Compile the pinned PHC Argon2 reference implementation into freestanding
# objects (no libc, no threads) for NEXORA authentication tools.
#
# The upstream source is unmodified; only compiled with NEXORA's freestanding
# flag set and -DARGON2_NO_THREADS. Allocators are supplied by nexora_argon2.h
# through argon2_context callbacks (mmap/munmap), so no libc malloc is needed.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

bash "$REPO_ROOT/scripts/fetch-argon2.sh"

# shellcheck source=../third_party/argon2.lock
source "$REPO_ROOT/third_party/argon2.lock"

require_command gcc

src_dir="$BUILD_DIR/third_party/phc-winner-argon2-$NEXORA_ARGON2_VERSION"
obj_dir="$BUILD_DIR/argon2-obj"

rm -rf -- "$obj_dir"
mkdir -p -- "$obj_dir"

log "Compiling pinned Argon2 $NEXORA_ARGON2_VERSION reference (freestanding, no threads)"
for src in src/argon2.c src/core.c src/ref.c src/blake2/blake2b.c; do
    obj="$obj_dir/$(basename "$src" .c).o"
    # Upstream has benign -Wtype-limits warnings on unsigned context fields;
    # suppress warnings for third-party code only (our code stays -Werror).
    gcc \
        -std=gnu11 \
        -O2 \
        -w \
        -ffreestanding \
        -fno-builtin \
        -fno-stack-protector \
        -fno-asynchronous-unwind-tables \
        -fno-unwind-tables \
        -fno-ident \
        -fno-pic \
        -fno-pie \
        -ffunction-sections \
        -fdata-sections \
        -mno-red-zone \
        -U_FORTIFY_SOURCE \
        -D_FORTIFY_SOURCE=0 \
        -DARGON2_NO_THREADS \
        -I "$src_dir/include" \
        -I "$src_dir/src" \
        -I "$src_dir/src/blake2" \
        -c "$src_dir/$src" \
        -o "$obj"
done
log "Argon2 objects ready: $obj_dir"

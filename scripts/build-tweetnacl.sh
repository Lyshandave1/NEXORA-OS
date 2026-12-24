#!/usr/bin/env bash
# Compile the pinned TweetNaCl source into freestanding object code for the
# NEXORA package/update signature verifiers (Phase 4).
#
# Compiled with -ffunction-sections -fdata-sections so the final link can
# garbage-collect unused primitives; only Ed25519 verification and its
# SHA-512 helper are retained. randombytes is referenced only by unused
# key-generation functions and is dropped by --gc-sections.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command sha256sum

bash "$REPO_ROOT/scripts/fetch-tweetnacl.sh"

out_dir="$NEXORA_TWEETNACL_OBJ_DIR"
mkdir -p -- "$out_dir"
obj="$out_dir/tweetnacl.o"

if [[ -s "$obj" && "$obj" -nt "$NEXORA_TWEETNACL_DIR/tweetnacl.c" \
      && "$obj" -nt "$NEXORA_TWEETNACL_DIR/tweetnacl.h" \
      && "$obj" -nt "$REPO_ROOT/scripts/build-tweetnacl.sh" ]] \
   || [[ "${NEXORA_FORCE_REBUILD:-0}" == "1" ]]; then
    :
else
    log "Compiling pinned TweetNaCl $NEXORA_TWEETNACL_VERSION (freestanding, Ed25519 verify)"
    gcc \
        -std=gnu11 \
        -Os \
        -Wall \
        -Wextra \
        -Wno-unused-parameter \
        -ffreestanding \
        -fno-builtin \
        -fno-stack-protector \
        -fno-asynchronous-unwind-tables \
        -fno-unwind-tables \
        -fno-ident \
        -fno-pic \
        -fno-pie \
        -mno-red-zone \
        -ffunction-sections \
        -fdata-sections \
        -I "$NEXORA_TWEETNACL_DIR" \
        -c "$NEXORA_TWEETNACL_DIR/tweetnacl.c" \
        -o "$obj"
fi

[[ -s "$obj" ]] || die "TweetNaCl object was not produced: $obj"
log "TweetNaCl object ready: $obj ($(stat -c %s -- "$obj") bytes)"

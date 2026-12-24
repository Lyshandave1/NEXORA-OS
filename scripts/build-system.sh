#!/usr/bin/env bash
# Compile the NEXORA-owned system manager, services and Phase 3 userland.
# Every binary is freestanding (raw syscalls, no libc) and audited by
# compile_freestanding for ELF64 format, no dynamic loader and no undefined
# symbols. Argon2id/BLAKE2b come from the pinned PHC Argon2 reference source
# compiled by build-argon2.sh into the WSL cache.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command readelf

out_dir="${NEXORA_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
mkdir -p -- "$out_dir"

bash "$REPO_ROOT/scripts/build-argon2.sh"

argon2_objs=(
    "$NEXORA_ARGON2_OBJ_DIR/argon2.o"
    "$NEXORA_ARGON2_OBJ_DIR/core.o"
    "$NEXORA_ARGON2_OBJ_DIR/ref.o"
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o"
    "$REPO_ROOT/system/auth/argon2_shims.c"
)

log "Compiling NEXORA system manager and services (freestanding, no libc)"
compile_freestanding "$REPO_ROOT/system/manager/nexora_init.c" \
    "$out_dir/nexora-init"
compile_freestanding "$REPO_ROOT/system/services/nexora_boot_report.c" \
    "$out_dir/nexora-boot-report"
compile_freestanding "$REPO_ROOT/system/services/nexora_heartbeat.c" \
    "$out_dir/nexora-heartbeat"
compile_freestanding "$REPO_ROOT/system/services/nexora_restart_probe.c" \
    "$out_dir/nexora-restart-probe"

log "Compiling NEXORA Phase 3 userland (Argon2id auth, shell, sandbox, packages)"
compile_freestanding "$REPO_ROOT/system/auth/nexora_passwd.c" \
    "$out_dir/nexora-passwd" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/auth/nexora_login.c" \
    "$out_dir/nexora-login" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/shell/nexora_sh.c" \
    "$out_dir/nexora-sh"
compile_freestanding "$REPO_ROOT/system/sandbox/nexora_sandbox.c" \
    "$out_dir/nexora-sandbox"
compile_freestanding "$REPO_ROOT/system/sandbox/nexora_probe.c" \
    "$out_dir/nexora-probe"
compile_freestanding "$REPO_ROOT/system/pkg/nexora_pkg.c" \
    "$out_dir/nexora-pkg" \
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o" -Wl,--gc-sections

: >"$out_dir/sizes.txt"
for name in nexora-init nexora-boot-report nexora-heartbeat nexora-restart-probe \
            nexora-passwd nexora-login nexora-sh nexora-sandbox nexora-probe \
            nexora-pkg; do
    bytes="$(stat -c %s -- "$out_dir/$name")"
    printf '%s %s bytes (static ELF64, no undefined symbols)\n' "$name" "$bytes" \
        >>"$out_dir/sizes.txt"
    log "  $name: $bytes bytes"
done
log "System binaries ready: $out_dir"

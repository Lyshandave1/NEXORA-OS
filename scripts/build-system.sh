#!/usr/bin/env bash
# Compile the NEXORA-owned system manager, services and Phase 3/4 userland.
# Every binary is freestanding (raw syscalls, no libc) and audited by
# compile_freestanding for ELF64 format, no dynamic loader and no undefined
# symbols. Argon2id/BLAKE2b come from the pinned PHC Argon2 reference source
# compiled by build-argon2.sh; Ed25519 signature verification comes from the
# pinned TweetNaCl reference source compiled by build-tweetnacl.sh into the
# WSL cache (no custom cryptography).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command readelf

out_dir="${NEXORA_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
mkdir -p -- "$out_dir"

bash "$REPO_ROOT/scripts/build-argon2.sh"
bash "$REPO_ROOT/scripts/build-tweetnacl.sh"

argon2_objs=(
    "$NEXORA_ARGON2_OBJ_DIR/argon2.o"
    "$NEXORA_ARGON2_OBJ_DIR/core.o"
    "$NEXORA_ARGON2_OBJ_DIR/ref.o"
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o"
    "$REPO_ROOT/system/auth/argon2_shims.c"
)
tweetnacl_obj="$NEXORA_TWEETNACL_OBJ_DIR/tweetnacl.o"

log "Compiling NEXORA system manager and services (freestanding, no libc)"
compile_freestanding "$REPO_ROOT/system/manager/nexora_init.c" \
    "$out_dir/nexora-init"
compile_freestanding "$REPO_ROOT/system/services/nexora_boot_report.c" \
    "$out_dir/nexora-boot-report"
compile_freestanding "$REPO_ROOT/system/services/nexora_heartbeat.c" \
    "$out_dir/nexora-heartbeat"
compile_freestanding "$REPO_ROOT/system/services/nexora_restart_probe.c" \
    "$out_dir/nexora-restart-probe"

log "Compiling NEXORA Phase 3/4 userland (auth, shell, sandbox, packages, apps, updates)"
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
compile_freestanding "$REPO_ROOT/system/apps/nexora_app.c" \
    "$out_dir/nexora-app"
compile_freestanding "$REPO_ROOT/system/pkg/nexora_pkg.c" \
    "$out_dir/nexora-pkg" \
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/update/nexora_update.c" \
    "$out_dir/nexora-update" \
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections

log "Compiling NEXORA Phase 5/8 desktop (freestanding software renderer + NXUI1 verifier)"
compile_freestanding "$REPO_ROOT/system/desktop/nexora_splash.c" \
    "$out_dir/nexora-splash"
compile_freestanding "$REPO_ROOT/system/desktop/nexora_desktop.c" \
    "$out_dir/nexora-desktop" \
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections

log "Compiling NEXORA Phase 6A/7/11/13 installer, connectivity, audio & vault (freestanding)"
compile_freestanding "$REPO_ROOT/system/installer/nexora_install.c" \
    "$out_dir/nexora-install" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/net/nexora_net.c" \
    "$out_dir/nexora-net"
compile_freestanding "$REPO_ROOT/system/services/nexora_audio.c" \
    "$out_dir/nexora-audio"
compile_freestanding "$REPO_ROOT/system/services/nexora_vault.c" \
    "$out_dir/nexora-vault" \
    "$NEXORA_ARGON2_OBJ_DIR/blake2b.o" -Wl,--gc-sections

: >"$out_dir/sizes.txt"
for name in nexora-init nexora-boot-report nexora-heartbeat nexora-restart-probe \
            nexora-passwd nexora-login nexora-sh nexora-sandbox nexora-probe \
            nexora-app nexora-pkg nexora-update nexora-splash nexora-desktop \
            nexora-install nexora-net nexora-audio nexora-vault; do
    bytes="$(stat -c %s -- "$out_dir/$name")"
    printf '%s %s bytes (static ELF64, no undefined symbols)\n' "$name" "$bytes" \
        >>"$out_dir/sizes.txt"
    log "  $name: $bytes bytes"
done
log "System binaries ready: $out_dir"

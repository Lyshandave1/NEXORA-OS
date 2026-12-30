#!/usr/bin/env bash
# Compile the MAWAX-owned system manager, services and Phase 3/4 userland.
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

out_dir="${MAWAX_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
mkdir -p -- "$out_dir"

bash "$REPO_ROOT/scripts/build-argon2.sh"
bash "$REPO_ROOT/scripts/build-tweetnacl.sh"

argon2_objs=(
    "$MAWAX_ARGON2_OBJ_DIR/argon2.o"
    "$MAWAX_ARGON2_OBJ_DIR/core.o"
    "$MAWAX_ARGON2_OBJ_DIR/ref.o"
    "$MAWAX_ARGON2_OBJ_DIR/blake2b.o"
    "$REPO_ROOT/system/auth/argon2_shims.c"
)
tweetnacl_obj="$MAWAX_TWEETNACL_OBJ_DIR/tweetnacl.o"

log "Compiling MAWAX system manager and services (freestanding, no libc)"
compile_freestanding "$REPO_ROOT/system/manager/mawax_init.c" \
    "$out_dir/mawax-init"
compile_freestanding "$REPO_ROOT/system/services/mawax_boot_report.c" \
    "$out_dir/mawax-boot-report"
compile_freestanding "$REPO_ROOT/system/services/mawax_heartbeat.c" \
    "$out_dir/mawax-heartbeat"
compile_freestanding "$REPO_ROOT/system/services/mawax_restart_probe.c" \
    "$out_dir/mawax-restart-probe"

log "Compiling MAWAX Phase 3/4 userland (auth, shell, sandbox, packages, apps, updates)"
compile_freestanding "$REPO_ROOT/system/auth/mawax_passwd.c" \
    "$out_dir/mawax-passwd" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/auth/mawax_login.c" \
    "$out_dir/mawax-login" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/shell/mawax_sh.c" \
    "$out_dir/mawax-sh"
compile_freestanding "$REPO_ROOT/system/sandbox/mawax_sandbox.c" \
    "$out_dir/mawax-sandbox"
compile_freestanding "$REPO_ROOT/system/sandbox/mawax_probe.c" \
    "$out_dir/mawax-probe"
compile_freestanding "$REPO_ROOT/system/apps/mawax_app.c" \
    "$out_dir/mawax-app"
compile_freestanding "$REPO_ROOT/system/pkg/mawax_pkg.c" \
    "$out_dir/mawax-pkg" \
    "$MAWAX_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/update/mawax_update.c" \
    "$out_dir/mawax-update" \
    "$MAWAX_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections

log "Compiling MAWAX Phase 5/8 desktop (freestanding software renderer + NXUI1 verifier)"
compile_freestanding "$REPO_ROOT/system/desktop/mawax_splash.c" \
    "$out_dir/mawax-splash"
compile_freestanding "$REPO_ROOT/system/desktop/mawax_desktop.c" \
    "$out_dir/mawax-desktop" \
    "$MAWAX_ARGON2_OBJ_DIR/blake2b.o" "$tweetnacl_obj" -Wl,--gc-sections

log "Compiling MAWAX Phase 6A/7/11/13 installer, connectivity, audio & vault (freestanding)"
compile_freestanding "$REPO_ROOT/system/installer/mawax_install.c" \
    "$out_dir/mawax-install" "${argon2_objs[@]}" -Wl,--gc-sections
compile_freestanding "$REPO_ROOT/system/net/mawax_net.c" \
    "$out_dir/mawax-net"
compile_freestanding "$REPO_ROOT/system/net/mawax_netd.c" \
    "$out_dir/mawax-netd"
compile_freestanding "$REPO_ROOT/system/services/mawax_audio.c" \
    "$out_dir/mawax-audio"
compile_freestanding "$REPO_ROOT/system/services/mawax_vault.c" \
    "$out_dir/mawax-vault" \
    "$MAWAX_ARGON2_OBJ_DIR/blake2b.o" -Wl,--gc-sections

: >"$out_dir/sizes.txt"
for name in mawax-init mawax-boot-report mawax-heartbeat mawax-restart-probe \
            mawax-passwd mawax-login mawax-sh mawax-sandbox mawax-probe \
            mawax-app mawax-pkg mawax-update mawax-splash mawax-desktop \
            mawax-install mawax-net mawax-netd mawax-audio mawax-vault; do
    bytes="$(stat -c %s -- "$out_dir/$name")"
    printf '%s %s bytes (static ELF64, no undefined symbols)\n' "$name" "$bytes" \
        >>"$out_dir/sizes.txt"
    log "  $name: $bytes bytes"
done
log "System binaries ready: $out_dir"

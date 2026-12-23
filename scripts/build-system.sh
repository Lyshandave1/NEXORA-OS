#!/usr/bin/env bash
# Compile the NEXORA-owned system manager and service binaries (Phase 2).
# Every binary is freestanding (raw syscalls, no libc) and audited by
# compile_freestanding for ELF64 format, no dynamic loader and no undefined
# symbols.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command nm
require_command readelf

out_dir="${NEXORA_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
mkdir -p -- "$out_dir"

log "Compiling NEXORA system manager and services (freestanding, no libc)"
compile_freestanding "$REPO_ROOT/system/manager/nexora_init.c" \
    "$out_dir/nexora-init"
compile_freestanding "$REPO_ROOT/system/services/nexora_boot_report.c" \
    "$out_dir/nexora-boot-report"
compile_freestanding "$REPO_ROOT/system/services/nexora_heartbeat.c" \
    "$out_dir/nexora-heartbeat"
compile_freestanding "$REPO_ROOT/system/services/nexora_restart_probe.c" \
    "$out_dir/nexora-restart-probe"

: >"$out_dir/sizes.txt"
for name in nexora-init nexora-boot-report nexora-heartbeat nexora-restart-probe; do
    bytes="$(stat -c %s -- "$out_dir/$name")"
    printf '%s %s bytes (static ELF64, no undefined symbols)\n' "$name" "$bytes" \
        >>"$out_dir/sizes.txt"
    log "  $name: $bytes bytes"
done
log "System binaries ready: $out_dir"

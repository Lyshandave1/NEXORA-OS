#!/usr/bin/env bash
# Build the NEXORA SDK sample application packages (Phase 4).
#
# welcome 1.0 -> build/apps (installed from the image for the QEMU test)
# welcome 1.1 -> build cache update staging (embedded in the signed update
#                bundle nexora-update-1.1.nxu)
# Both are compiled with the NEXORA SDK (tools/nexora-sdk/build-app.sh) and
# signed with the development Ed25519 update key.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3
ensure_update_keys

apps_out="${NEXORA_APPS_DIR:-$ARTIFACT_DIR/apps}"
update_nxp="$BUILD_DIR/update-nxp"
mkdir -p -- "$apps_out" "$update_nxp"

log "Building NEXORA SDK sample app welcome 1.0"
bash "$REPO_ROOT/tools/nexora-sdk/build-app.sh" \
    "$REPO_ROOT/applications/welcome/app.json" "$apps_out"

log "Building NEXORA SDK external sandboxed GUI app notes 1.0"
bash "$REPO_ROOT/tools/nexora-sdk/build-app.sh" \
    "$REPO_ROOT/applications/notes/app.json" "$apps_out"

log "Building NEXORA SDK sample app welcome 1.1 (update staging)"
bash "$REPO_ROOT/tools/nexora-sdk/build-app.sh" \
    "$REPO_ROOT/applications/welcome/app-1.1.json" "$update_nxp"

log "App packages ready: $apps_out ($(ls -1 "$apps_out"/*.nxp | wc -l) packages)"

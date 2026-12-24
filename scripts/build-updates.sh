#!/usr/bin/env bash
# Build the signed NEXORA update bundle (Phase 4) and its negative fixtures.
#
# Runs build-packages (system packages 1.0) and build-apps (welcome 1.0/1.1)
# first through the caller, or directly; the bundle for version 1.1 carries
# nexora-hello 1.1 and nexora-app-welcome 1.1. Outputs:
#   build/updates/nexora-update-1.1.nxu            signed bundle
#   build/updates/nexora-update-1.1-tampered.nxu   byte-flipped bundle fixture
#   build/updates/nexora-hello-1.0-tampered.nxp    byte-flipped package fixture
#   build/updates/manifest.json

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3
ensure_update_keys

bash "$REPO_ROOT/scripts/build-packages.sh"
bash "$REPO_ROOT/scripts/build-apps.sh"

packages_dir="${NEXORA_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
apps_dir="${NEXORA_APPS_DIR:-$ARTIFACT_DIR/apps}"
updates_dir="${NEXORA_UPDATES_DIR:-$ARTIFACT_DIR/updates}"
update_nxp="$BUILD_DIR/update-nxp"
work="$BUILD_DIR/update-hello-1.1"

rm -rf -- "$work" "$updates_dir"
mkdir -p -- "$update_nxp" "$work" "$updates_dir"

log "Building nexora-hello 1.1 package (update staging)"
NEXORA_UPDATE_KEY="$NEXORA_UPDATE_KEY_DIR/update.key" \
    python3 "$REPO_ROOT/scripts/build-packages.py" \
    --spec "$REPO_ROOT/scripts/package-specs/nexora-hello-1.1.json" \
    --out "$work"

[[ -s "$work/nexora-hello-1.1.nxp" ]] || die "nexora-hello 1.1 package was not built"
[[ -s "$update_nxp/nexora-app-welcome-1.1.nxp" ]] || die "welcome 1.1 app package was not built"
[[ -s "$packages_dir/nexora-hello-1.0.nxp" ]] || die "nexora-hello 1.0 package missing"

python3 "$REPO_ROOT/scripts/build-updates.py" \
    --out "$updates_dir" \
    --version 1.1 \
    --signing-key "$NEXORA_UPDATE_KEY_DIR/update.key" \
    --package "$work/nexora-hello-1.1.nxp" \
    --package "$update_nxp/nexora-app-welcome-1.1.nxp" \
    --tamper-package "$packages_dir/nexora-hello-1.0.nxp"

log "Update artifacts ready: $updates_dir"
ls -1 "$updates_dir"

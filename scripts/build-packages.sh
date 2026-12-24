#!/usr/bin/env bash
# Build the deterministic, Ed25519-signed NEXORA .nxp package artifacts (Phase 4).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3
ensure_update_keys

out_dir="${NEXORA_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
mkdir -p -- "$out_dir"
NEXORA_UPDATE_KEY="$NEXORA_UPDATE_KEY_DIR/update.key" \
    python3 "$REPO_ROOT/scripts/build-packages.py" --out "$out_dir"

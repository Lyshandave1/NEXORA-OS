#!/usr/bin/env bash
# Build the deterministic, Ed25519-signed MAWAX .nxp package artifacts (Phase 4).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3
ensure_update_keys

out_dir="${MAWAX_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
mkdir -p -- "$out_dir"
MAWAX_UPDATE_KEY="$MAWAX_UPDATE_KEY_DIR/update.key" \
    python3 "$REPO_ROOT/scripts/build-packages.py" --out "$out_dir"

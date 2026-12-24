#!/usr/bin/env bash
# Build the deterministic NEXORA .nxp package artifacts (Phase 3).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3

out_dir="${NEXORA_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
mkdir -p -- "$out_dir"
python3 "$REPO_ROOT/scripts/build-packages.py" --out "$out_dir"

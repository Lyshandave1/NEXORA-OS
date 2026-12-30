#!/usr/bin/env bash
# MAWAX SDK application packaging entry point (Phase 4).
#
# Usage: build-app.sh <app.json> <output-directory>
#
# Compiles the freestanding application, generates its per-app sandbox profile
# and produces a signed, reproducible .nxp package. The MAWAX development
# Ed25519 signing key in the WSL build cache is used; the guest verifies the
# package against /etc/mawax/update.pub.

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../../scripts/lib.sh"

if [[ $# -ne 2 ]]; then
    echo "usage: build-app.sh <app.json> <output-directory>" >&2
    exit 2
fi

require_command python3
ensure_update_keys

python3 "$REPO_ROOT/tools/mawax-sdk/build_app.py" "$1" "$2" \
    --signing-key "${MAWAX_UPDATE_KEY:-$MAWAX_UPDATE_KEY_DIR/update.key}"

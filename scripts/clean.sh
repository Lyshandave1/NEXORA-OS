#!/usr/bin/env bash
# Remove generated outputs from the repository. With --all also remove the
# WSL build cache (kernel source, downloads and compiled kernel objects).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

log "Removing generated repository outputs: $ARTIFACT_DIR"
if [[ -e "$ARTIFACT_DIR" ]]; then
    chmod -R u+w -- "$ARTIFACT_DIR" 2>/dev/null || true
    rm -rf -- "$ARTIFACT_DIR"
fi

if [[ "${1:-}" == "--all" ]]; then
    log "Removing WSL build cache: $BUILD_DIR"
    chmod -R u+w -- "$BUILD_DIR" 2>/dev/null || true
    rm -rf -- "$BUILD_DIR"
fi

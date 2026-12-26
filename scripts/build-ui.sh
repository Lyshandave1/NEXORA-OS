#!/usr/bin/env bash
# Compile the Phase 8 TypeScript UI source (ui/src/*.ts) on the host and sign
# it into a deterministic Ed25519-signed NXUI1 bundle (build/ui/nexora-desktop.nxui).
# Host Node.js is build tooling only and is never shipped in NEXORA OS.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command python3
require_command openssl
ensure_update_keys

node_bin=""
if command -v node >/dev/null 2>&1; then
    node_bin="$(command -v node)"
elif [[ -x "/mnt/c/Program Files/nodejs/node.exe" ]]; then
    node_bin="/mnt/c/Program Files/nodejs/node.exe"
else
    die "Node.js 22+ is required on the host to compile ui/src/*.ts"
fi

ui_out_dir="${NEXORA_UI_DIR:-$ARTIFACT_DIR/ui}"
mkdir -p -- "$ui_out_dir"
payload_tmp="$BUILD_DIR/nexora-desktop.nxui.payload"

log "Compiling Phase 8 TypeScript UI (ui/src/*.ts) on host"
if [[ "$node_bin" == *.exe ]]; then
    win_compiler="$(wslpath -w "$REPO_ROOT/ui/src/compiler.ts")"
    win_payload="$(wslpath -w "$payload_tmp")"
    "$node_bin" "$win_compiler" "$win_payload"
else
    "$node_bin" "$REPO_ROOT/ui/src/compiler.ts" "$payload_tmp"
fi

python3 "$REPO_ROOT/scripts/sign-ui-bundle.py" \
    --payload "$payload_tmp" \
    --key "$NEXORA_UPDATE_KEY_DIR/update.key" \
    --out "$ui_out_dir/nexora-desktop.nxui" \
    --tampered-out "$ui_out_dir/nexora-desktop-tampered.nxui"

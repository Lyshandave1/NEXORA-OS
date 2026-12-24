#!/usr/bin/env bash
# Generate/check the NEXORA development Secure Boot signing keys (Phase 2/3).
# Keys live only in the WSL build cache and are never committed or shipped in
# the ISO. OVMF variable stores with these keys enrolled are created on demand
# by make_secureboot_vars (scripts/lib.sh).

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command openssl
ensure_secureboot_keys

log "Secure Boot development keys: $NEXORA_KEY_DIR"
for name in pk kek db; do
    fingerprint="$(openssl x509 -in "$NEXORA_KEY_DIR/$name.crt" -noout \
        -fingerprint -sha256 | cut -d= -f2)"
    log "  $name cert sha256 fingerprint: $fingerprint"
done
log "These are development keys; production key custody/enrollment is planned for a later phase."

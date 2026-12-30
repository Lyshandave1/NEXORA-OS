#!/usr/bin/env bash
# Generate/check the MAWAX development Ed25519 update signing key (Phase 4).
# The private key lives only in the WSL build cache (never committed, never
# shipped in the ISO); the raw 32-byte public key (64 hex chars + newline) is
# staged into the rootfs as /etc/mawax/update.pub for package/update
# signature verification. This is a development key: production key custody
# is deferred to a later hardening phase.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command openssl
ensure_update_keys

log "Update signing development key directory: $MAWAX_UPDATE_KEY_DIR"
log "  private key (never shipped): update.key (Ed25519, mode 0600)"
log "  public key (staged to /etc/mawax/update.pub): $(tr -d '\n' <"$MAWAX_UPDATE_KEY_DIR/update.pub")"
log "These are development keys; production key custody/enrollment is planned for a later phase."

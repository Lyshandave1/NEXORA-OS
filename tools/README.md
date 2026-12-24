# tools/

Phase 4 includes the NEXORA SDK:

- `nexora-sdk/include/nexora_app.h` - minimal freestanding app helpers
  (console/syscall wrappers and an atomic state-write helper).
- `nexora-sdk/build_app.py` - compiles a NEXORA application source with the
  freestanding/static/no-pie flags, audits the ELF for no dynamic loader and
  no undefined symbols, generates the root-owned sandbox profile from the
  manifest `ro`/`rw` lists, and packages the binary, profile and data files
  through `scripts/build-packages.py` as a signed `.nxp`.
- `nexora-sdk/build-app.sh` - convenience wrapper that builds an app with the
  development update signing key.

Additional developer tooling, image builders and host utilities beyond the
SDK are planned for later phases. Phase 1-4 build scripts live in `scripts/`.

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
SDK are planned for later phases. Phase 1-5 build scripts live in `scripts/`.

Phase 5 build/test tooling covers QEMU/OVMF only; it does not build physical
laptop drivers, USB/SATA/NVMe/GPU/ACPI drivers, a real-disk installer or
hardware test images. Hardware enablement and per-model physical laptop
validation are planned in `docs/roadmap.md` Phase 6, with no 100% compatibility
guarantee across all laptop brands or ports.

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
laptop drivers, USB/SATA/NVMe/GPU/ACPI drivers, a real-disk installer, browser
packages or hardware test images. Hardware enablement and per-model physical
laptop validation are planned in `docs/roadmap.md` Phase 6A (installer/first-
boot sign-in) and Phase 6B (physical hardware), with no 100% compatibility
guarantee across all laptop brands or ports. **Brave is the planned target
browser** (roadmap Phase 7, not started): no browser build/packaging tooling
exists yet, and Brave integration needs runtime/sandbox/signing/provenance
work before tooling can be added. Functional Settings/Appearance UI and
everyday apps are roadmap Phase 8; Wi-Fi/Bluetooth/networking drivers, firmware
and UI are roadmap Phase 9. No build/packaging tooling for those exists yet.

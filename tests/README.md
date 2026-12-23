# tests/

Phase 1 (M1) automated verification:

- `qemu_boot_test.py` (`make test`) - boots `build/nexora.iso` under
  QEMU/OVMF with 2048 MB RAM and 2 vCPU, checks the serial console banner and
  readiness line, captures the framebuffer as a PNG, and rejects blank
  screens or kernel panic text. Evidence goes to `build/artifacts/`.
- `qemu_debug_test.py` (`make debug`) - starts QEMU paused with a gdbstub,
  connects GDB with `build/kernel/vmlinux`, sets hardware breakpoints on
  `start_kernel` and `kernel_init`, and verifies the hit addresses against
  `build/kernel/System.map`.

Run from the repository root inside WSL2 after `make iso` (the make targets
build dependencies automatically). See `docs/build-and-test.md` for options
and evidence file descriptions.

# tests/

Phase 2 (M2) automated verification:

- `qemu_boot_test.py` (`make test`) - boots the signed `build/nexora.iso`
  under QEMU/OVMF with Secure Boot enabled and NEXORA development PK/KEK/db
  enrolled, with a private copy of `build/nexora-rootfs.ext4` attached as
  virtio-blk. Verifies the signed boot, stage 1 switch-root, system manager
  banner, boot report (Secure Boot=1, lockdown=integrity, ext4 root,
  boot-count=1), heartbeat daemon startup, supervision restart probe,
  framebuffer screenshot (non-blank PNG), then a second boot of the same
  root filesystem reporting boot-count=2, and finally that the unsigned
  companion ISO is rejected by OVMF Secure Boot. Evidence goes to
  `build/artifacts/` with `m2-` prefixes.
- `qemu_debug_test.py` (`make debug`) - starts the signed ISO under Secure
  Boot OVMF paused with a gdbstub, connects GDB with `build/kernel/vmlinux`,
  sets hardware breakpoints on `start_kernel` and `kernel_init`, and verifies
  the hit addresses against `build/kernel/System.map`.

Run from the repository root inside WSL2 after `make iso` (the make targets
build dependencies automatically). See `docs/build-and-test.md` for options
and evidence file descriptions.

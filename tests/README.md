# tests/

Phase 2/3 automated verification:

- `package_test.py` (`make test-package`, first step of `make test`) - host
  reproducibility test for the deterministic `.nxp` package format: builds
  `nexora-hello-1.0.nxp` twice in isolated directories, requires
  byte-identical package and manifest output matching `build/packages/`,
  validates the `NXPKG1` header/entries/BLAKE2b-256 digest, and confirms a
  flipped payload byte is detected. Evidence: `build/artifacts/m3-package-test.json`.
- `qemu_boot_test.py` (part of `make test`) - boots the signed
  `build/nexora.iso` under QEMU/OVMF with Secure Boot enabled and NEXORA
  development PK/KEK/db enrolled, with a private copy of
  `build/nexora-rootfs.ext4` attached as virtio-blk. Verifies the signed boot,
  stage 1 switch-root, system manager banner, boot report (Secure Boot=1,
  lockdown=integrity, ext4 root, boot-count=1), heartbeat daemon startup,
  supervision restart probe, framebuffer screenshot (non-blank PNG), then a
  second boot of the same root filesystem reporting boot-count=2, and finally
  that the unsigned companion ISO is rejected by OVMF Secure Boot. Evidence
  goes to `build/artifacts/` with `m2-` prefixes.
- `qemu_userland_test.py` (`make test-userland`, part of `make test`) - boots
  the signed ISO under Secure Boot OVMF and drives the QEMU serial console
  over a Unix socket: Argon2id wrong/correct logins for `root` and `nexora`
  without password echo, shell built-ins/external commands, privilege
  separation (`users.conf` denied, package install root-only), `nexora-pkg`
  verify/install/list/idempotence and extracted payload reads, unsandboxed and
  Landlock+seccomp sandboxed `nexora-probe` (allowed read ok, denied read
  `EACCES` errno=13, socket `EPERM` errno=1 from the PID-1-inherited
  default-deny filter), and login daemon restart after shell exit. Evidence:
  `build/artifacts/m3-userland-serial.log`, `m3-userland-test.json`,
  `m3-qemu.log`.
- `qemu_debug_test.py` (`make debug`) - starts the signed ISO under Secure
  Boot OVMF paused with a gdbstub, connects GDB with `build/kernel/vmlinux`,
  sets hardware breakpoints on `start_kernel` and `kernel_init`, and verifies
  the hit addresses against `build/kernel/System.map`.

Run from the repository root inside WSL2 after `make iso` (the make targets
build dependencies automatically). See `docs/build-and-test.md` for options,
development credentials and evidence file descriptions.

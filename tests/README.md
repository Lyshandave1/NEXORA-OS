# tests/

Phase 2/3/4 automated verification:

- `package_test.py` (`make test-package`, first step of `make test`) - host
  reproducibility/signature test for the deterministic signed `.nxp` package
  format: builds `nexora-hello-1.0.nxp` twice in isolated directories,
  requires byte-identical package and manifest output matching
  `build/packages/`, verifies the 64-byte Ed25519 signature prefix against the
  development update public key, validates the `NXPKG2` header, BLAKE2b-256
  payload digest and sorted entries, and confirms payload/signature tampering
  is detected. Evidence: `build/artifacts/m4-package-test.json`.
- `update_test.py` (`make test-update`, part of `make test`) - host
  reproducibility/signature test for the signed `NXUPD1` update bundle:
  builds the SDK app 1.1 package, `nexora-hello-1.1.nxp` and
  `nexora-update-1.1.nxu` twice, requires deterministic output matching
  `build/updates/`, verifies the bundle Ed25519 signature and every embedded
  package signature/digest/filename, and confirms tampered bundle/package and
  wrong-key verification are rejected. Evidence:
  `build/artifacts/m4-update-test.json`.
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
  separation (`users.conf` denied, package install root-only), signed
  `nexora-pkg` verify/install/list/idempotence and extracted payload reads,
  unsandboxed and Landlock+seccomp sandboxed `nexora-probe` (allowed read ok,
  denied read `EACCES` errno=13, socket `EPERM` errno=1 from the
  PID-1-inherited default-deny filter), and login daemon restart after shell
  exit. Evidence: `build/artifacts/m3-userland-serial.log`,
  `m3-userland-test.json`, `m3-qemu.log`.
- `qemu_m4_test.py` (`make test-m4`, part of `make test`) - boots the signed
  ISO under Secure Boot OVMF and drives the serial console: signed package
  verify for hello/welcome 1.0 and tampered-package rejection
  (`reason=signature`), installs, `nexora-app run welcome` as root and uid
  1000 (Landlock+seccomp profile applied, `users.conf` denied, socket blocked,
  per-user state written), tampered update bundle rejection, signed update
  1.1 apply (`files=6`), verification of updated files/app/DB/state, rollback
  restoring 1.0 and removing 1.1 artifacts (`files=10`), root-only
  apply/rollback, and unprivileged welcome 1.0 state write. Evidence:
  `build/artifacts/m4-qemu-test.json`, `m4-userland-serial.log`,
  `m4-qemu.log`.
- `qemu_debug_test.py` (`make debug`) - starts the signed ISO under Secure
  Boot OVMF paused with a gdbstub, connects GDB with `build/kernel/vmlinux`,
  sets hardware breakpoints on `start_kernel` and `kernel_init`, and verifies
  the hit addresses against `build/kernel/System.map`.

Run from the repository root inside WSL2 after `make iso` (the make targets
build dependencies automatically). See `docs/build-and-test.md` for options,
development credentials and evidence file descriptions.

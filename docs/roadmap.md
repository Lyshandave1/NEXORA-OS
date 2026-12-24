# NEXORA OS roadmap

This roadmap is indicative. Phase 1, Phase 2 and Phase 3 are the milestones
implemented in this repository.

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | **Implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed EFI-stub kernel image with Secure Boot verification (OVMF + NEXORA dev PK/KEK/db), stage 1 initramfs switch-root to persistent NEXORA ext4 root filesystem, NEXORA freestanding system/service manager (PID 1) with oneshot + supervised daemon services and restart handling | **Implemented and verified** (2026-12-23); full UKI container, installer, FDE/LUKS2 + Argon2id deferred |
| 3 | NEXORA userland | Argon2id authentication/login, base CLI + shell, application sandbox policy foundation (Landlock + seccomp), deterministic BLAKE2b-256 `.nxp` package format + package manager, PID-1-inherited default-deny network policy | **Implemented and verified** (2026-12-24) for the above; **FDE/LUKS2 unlock flow and installer/partitioning explicitly deferred** (host lacked cryptsetup tooling), signed atomic updates deferred |
| 4 | Applications and updates | Application runtime and SDK, sandbox profiles, signed atomic update system, NEXORA applications, **FDE/LUKS2 + installer if not completed earlier** | Planned |
| 5 | Desktop experience and release hardening | Graphical boot splash, graphical login, desktop shell/compositor, software rendering at 1280x720, polish, benchmark and hardware validation against the lightweight budgets | Planned (splash/login graphical UX is planned for this phase) |

## Phase 2 deliverables

- `kernel/config/` fragment + resolved tracked config including `virtio-blk`,
  `ext4`, `efivarfs`, `securityfs`, lockdown LSM forced to integrity mode.
- `init/nexora_init.c` + `scripts/build-init.sh` - freestanding stage 1 init
  and ~12 KB initramfs (mount devtmpfs/proc/sysfs, wait for `/dev/vda`,
  mount ext4 root, move mounts, switch-root to `/sbin/nexora-init`).
- `system/include/nexora_user.h` - shared header-only freestanding runtime.
- `system/manager/nexora_init.c` + `scripts/build-system.sh` - freestanding
  NEXORA system manager: runtime mounts, `securityfs`/`efivarfs`, oneshot
  services, daemon supervision/restart, child reaping, text banner.
- `system/services/` - `boot-report` oneshot (persistent boot counter + kernel/
  root/Secure Boot/lockdown report), `heartbeat` daemon, `restart-probe`
  supervision probe daemon.
- `rootfs/` overlay (`/etc/nexora-release`, `/etc/nexora/services.conf`) and
  `scripts/build-rootfs.sh` - 64 MB persistent ext4 root image (root-owned,
  `e2fsck` clean).
- `scripts/build-keys.sh` + `scripts/lib.sh` - development RSA-3072/SHA-256
  PK/KEK/db generation in WSL cache and per-run OVMF Secure Boot variable
  stores via `virt-fw-vars`.
- `scripts/build-iso.sh` - signs kernel EFI stub with `sbsign`, verifies
  with `sbverify`, builds signed `nexora.iso` + `nexora-unsigned.iso`, both
  embedding `/nexora/rootfs.ext4`.
- `scripts/run-qemu.sh`, `tests/qemu_boot_test.py` (`make test`),
  `tests/qemu_debug_test.py` (`make debug`) - Secure Boot QEMU verification:
  two signed boots with persistent `boot-count=1` then `2`, service restart
  evidence, framebuffer screenshot, unsigned ISO rejection, GDB breakpoints.
- Documentation updated for Phase 2 truths and explicit deferred items.

## Phase 3 deliverables (M3, verified 2026-12-24)

- `third_party/argon2.lock`, `scripts/fetch-argon2.sh`,
  `scripts/build-argon2.sh` - pinned PHC Argon2 reference `20190702`
  (SHA-256 verified, `CC0-1.0 OR Apache-2.0`), freestanding objects for
  Argon2id and BLAKE2b.
- `system/include/nexora_argon2.h`, `system/auth/nexora_passwd.c`,
  `system/auth/argon2_shims.c` - Argon2id `m=16384,t=2,p=1` hashing/PHC
  verify helpers, no custom crypto.
- `system/auth/nexora_login.c` (`/sbin/nexora-login`) - serial-console
  Argon2id login daemon with root-owned `/etc/nexora/users.conf`, no password
  echo, gid/uid drop and shell exec; added to
  `rootfs/etc/nexora/services.conf`.
- `system/shell/nexora_sh.c` (`/usr/bin/nexora-sh`) - base CLI built-ins
  (`help echo id whoami uname pwd cd ls cat mkdir rm clear exit`) and
  external command execution.
- `system/include/nexora_seccomp.h`, `system/sandbox/nexora_sandbox.c`
  (`/usr/bin/nexora-sandbox`) - Landlock ruleset + stacked seccomp-BPF deny
  list, `no_new_privs`, fail-closed.
- `system/sandbox/nexora_probe.c` (`/usr/bin/nexora-probe`) and
  `rootfs/etc/nexora/probe-{allowed,denied}` fixtures for verification.
- `system/manager/nexora_init.c` - PID-1-inherited seccomp-BPF default-deny
  network/io_uring filter installed before spawning services; kernel config
  adds `SECCOMP`, `SECCOMP_FILTER`, `SECURITY_LANDLOCK`, and the minimal
  `NET`/`INET` build dependency (IPv6/UNIX/PACKET/NETDEVICES/NIC drivers off,
  `-nic none`).
- `scripts/build-packages.py`/`.sh` and `system/pkg/nexora_pkg.c` - deterministic
  `NXPKG1` `.nxp` format with BLAKE2b-256 payload digest (demo
  `nexora-hello-1.0.nxp`, 221 bytes), root-only allowlisted install, package
  DB `/var/lib/nexora/packages.db`, idempotent install and list.
- `scripts/build-system.sh`, `scripts/build-rootfs.sh`, `scripts/lib.sh` -
  build/audit all Phase 3 freestanding binaries, generate dev Argon2id
  accounts, stage `.nxp` packages and users/fixtures into the 64 MB ext4
  image with correct ownership/modes (`/home/nexora` 1000:1000, users.conf
  0600).
- `tests/package_test.py` and `tests/qemu_userland_test.py`, Makefile targets
  `test-package`, `test-userland`, and `make test` running package
  reproducibility + Phase 2 boot regression + interactive M3 test; evidence
  under `build/artifacts/m3-*`.
- Documentation updated with Phase 3 truths and explicit deferrals.

## Deferred beyond Phase 3

- **Full-disk encryption (dm-crypt/LUKS2 + Argon2id)** and its unlock flow
  (not implemented in M3: verification host had no `cryptsetup` and apt access
  was blocked; root filesystem remains unencrypted ext4).
- **Installer/partitioning**, single-disk layout, installer-time Argon2id
  credential enrollment and Secure Boot key enrollment.
- **Signed atomic updates** (`.nxp` signatures, A/B switching, rollback).
- Full structured PE/COFF unified kernel image (UKI) with production key
  custody, MOK/Microsoft UEFI CA path, dbx revocation, recovery/rollback.
- Broader application sandbox profiles/IPC mediation, desktop/graphical
  splash/login, physical-hardware validation.

## Non-goals until later phases

- Running `.exe` or macOS applications (not promised; inspiration only, no
  Windows/Apple code)
- Using an existing distribution as the OS base (prohibited; WSL2 Ubuntu is
  build tooling only)
- Telemetry or network-enabled services
- Custom cryptography

## Budgets to validate across phases

| Budget | Target | Status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | Phase 1: 33 MB; Phase 2/3: 101 MB / 96 MiB (includes 64 MB ext4 root image) |
| Idle RAM (full OS) | <= 512 MB | Not measured with desktop; Phase 3 runs PID 1 + three tiny daemons + freestanding login/shell |
| Minimum RAM | 2 GB (4 GB recommended) | Boot/debug/M3 tests use 2 GB |
| Storage | 16 GB min (32 GB recommended) | Root image is 64 MB; installer/partition layout deferred |
| Display | 1280x720 software rendering | Text fb 1280x800 verified; desktop rendering to be validated in Phase 5 |
| Security | Signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates, default-deny network, no telemetry, no custom crypto | Phase 3: signed boot/Secure Boot dev workflow + integrity lockdown + Argon2id auth/login + Landlock/seccomp sandbox foundation + deterministic `.nxp` package manager + inherited seccomp default-deny network; FDE/LUKS2, installer and signed updates deferred; no telemetry; no custom crypto; tracked in `docs/security.md` |

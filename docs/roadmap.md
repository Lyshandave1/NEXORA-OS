# NEXORA OS roadmap

This roadmap is indicative. Phase 1 and Phase 2 are the current milestones
with implementation in this repository.

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | **Implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed EFI-stub kernel image with Secure Boot verification (OVMF + NEXORA dev PK/KEK/db), stage 1 initramfs switch-root to persistent NEXORA ext4 root filesystem, NEXORA freestanding system/service manager (PID 1) with oneshot + supervised daemon services and restart handling | **Implemented and verified** (2026-12-23); full UKI container, installer, FDE/LUKS2 + Argon2id deferred |
| 3 | NEXORA userland | Argon2id authentication, FDE/LUKS2 unlock flow, installer/partitioning, package manager and reproducible package format, base CLI utilities, default-deny network policy, sandbox policy foundation | Planned |
| 4 | Applications and updates | Application runtime and SDK, app sandboxing, signed atomic update system, NEXORA applications | Planned |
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

## Deferred beyond Phase 2

- Full-disk encryption (dm-crypt/LUKS2 + Argon2id) and Argon2id
  authentication.
- Installer and single-disk/partitioning layout, key enrollment at install
  time.
- Full structured PE/COFF unified kernel image (UKI) with production key
  custody, MOK/Microsoft UEFI CA path, dbx revocation, recovery/rollback.
- Package manager, signed atomic updates, default-deny network policy
  implementation, application sandboxing, desktop/graphical splash/login,
  physical-hardware validation.
- Project license selection (TBD).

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
| Base ISO size | <= 2 GB | Phase 1: 33 MB; Phase 2: 97 MB (includes 64 MB ext4 root image) |
| Idle RAM (full OS) | <= 512 MB | Not measured with desktop; Phase 2 runs PID 1 + two tiny daemons |
| Minimum RAM | 2 GB (4 GB recommended) | Boot/debug tests use 2 GB |
| Storage | 16 GB min (32 GB recommended) | Phase 2 root image is 64 MB; installer/partition layout planned |
| Display | 1280x720 software rendering | Phase 2 text fb 1280x800 verified; desktop rendering to be validated in Phase 5 |
| Security | Signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates, default-deny network, no telemetry, no custom crypto | Phase 2: signed boot/Secure Boot dev workflow + integrity lockdown + no network stack + no telemetry + no custom crypto; FDE/auth/sandboxing/updates deferred; tracked in `docs/security.md` |

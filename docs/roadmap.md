# NEXORA OS roadmap

This roadmap is indicative. Phase 1 is the current milestone and the only
phase with implementation in this repository.

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | **Implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed unified kernel image and Secure Boot workflow, initramfs transition to the NEXORA system/service manager, persistent NEXORA root filesystem, installer foundation, filesystem and storage drivers, FDE design/implementation (dm-crypt/LUKS2 + Argon2id) | Planned |
| 3 | NEXORA userland | NEXORA init/service manager, Argon2id authentication, package manager and reproducible package format, base CLI utilities, default-deny network policy, sandbox policy foundation | Planned |
| 4 | Applications and updates | Application runtime and SDK, app sandboxing, signed atomic update system, NEXORA applications | Planned |
| 5 | Desktop experience and release hardening | Graphical boot splash, graphical login, desktop shell/compositor, software rendering at 1280x720, polish, benchmark and hardware validation against the lightweight budgets | Planned (splash/login graphical UX is planned for this phase) |

## Phase 1 deliverables

- `init/nexora_init.c` freestanding PID 1 (no libc, raw syscalls)
- `kernel/source.lock` pin for Linux 6.18.70 with SHA-256 verification
- `kernel/config/` seed fragment and resolved tracked config
- `scripts/` build, setup, doctor, QEMU run and clean tooling for WSL2
- `tests/qemu_boot_test.py` headless QEMU/OVMF verification
- `tests/qemu_debug_test.py` QEMU gdbstub + GDB breakpoint verification
- `docs/` architecture, build/test, security, provenance, roadmap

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
| Base ISO size | <= 2 GB | Phase 1: 33 MB |
| Idle RAM (full OS) | <= 512 MB | To measure once services/desktop exist |
| Minimum RAM | 2 GB (4 GB recommended) | Boot test uses 2 GB |
| Storage | 16 GB min (32 GB recommended) | Applies once persistent root/installer exist |
| Display | 1280x720 software rendering | Phase 1 text fb 1280x800 verified; desktop rendering to be validated in Phase 5 |
| Security | Signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates, default-deny network, no telemetry, no custom crypto | Phase 1 baseline only; tracked in `docs/security.md` |

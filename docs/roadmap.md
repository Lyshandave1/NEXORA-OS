# NEXORA OS roadmap

This roadmap is indicative. Phase 1, Phase 2, Phase 3 and Phase 4 are the
milestones implemented in this repository; Phase 1 is fully complete, while
Phases 2-4 are complete for their implemented scope with explicitly deferred
sub-items listed below. Phase 5 has not started yet.

## Progress checklist

- [x] **Phase 1 (M1) - Bring-up** - complete (2026-12-23)
  - [x] Pinned upstream Linux 6.18.70 kernel and tracked config
  - [x] NEXORA freestanding PID 1 in initramfs
  - [x] UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test
  - [x] Baseline hardening and docs
- [x] **Phase 2 (M2) - Boot chain and base system** - complete for implemented scope (2026-12-23)
  - [x] Signed kernel EFI stub + Secure Boot (OVMF dev PK/KEK/db)
  - [x] Stage 1 initramfs switch-root to persistent ext4 root
  - [x] NEXORA system manager (PID 1), oneshot + supervised daemons, restart handling
  - [ ] Full PE/COFF UKI container *(deferred)*
  - [ ] FDE/LUKS2 + Argon2id unlock, installer/partitioning *(deferred)*
- [x] **Phase 3 (M3) - NEXORA userland** - complete for implemented scope (2026-12-24)
  - [x] Argon2id authentication/login + privilege separation
  - [x] Freestanding shell / base CLI
  - [x] Landlock + seccomp sandbox foundation
  - [x] Deterministic BLAKE2b-256 `.nxp` package verify/install/list
  - [x] PID-1-inherited default-deny network policy
  - [ ] FDE/LUKS2 unlock flow, installer/partitioning *(deferred)*
- [x] **Phase 4 (M4) - Applications and updates** - complete for implemented scope (2026-12-24)
  - [x] Pinned TweetNaCl Ed25519 verification + dev update signing key
  - [x] Signed reproducible `NXPKG2` packages (`nexora-pkg`)
  - [x] Per-app sandbox profile runtime (`nexora-app`) + shared Landlock helper
  - [x] NEXORA SDK + signed sample app `welcome` (1.0 and 1.1)
  - [x] Signed `NXUPD1` atomic update/rollback (`nexora-update`)
  - [x] Host + QEMU M4 tests, full regression, documentation
  - [ ] FDE/LUKS2 + Argon2id unlock, installer/partitioning *(deferred)*
- [ ] **Phase 5 - Desktop experience and release hardening** - planned
  - [ ] Graphical boot splash, graphical login, desktop shell/compositor
  - [ ] Software rendering at 1280x720, apps/GUI integration
  - [ ] Benchmarks + hardware validation against lightweight budgets
  - [ ] FDE/installer/production key custody

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | ✅ **Done / implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed EFI-stub kernel image with Secure Boot verification (OVMF + NEXORA dev PK/KEK/db), stage 1 initramfs switch-root to persistent NEXORA ext4 root filesystem, NEXORA freestanding system/service manager (PID 1) with oneshot + supervised daemon services and restart handling | ✅ **Done for implemented scope** (2026-12-23); ⬜ full UKI container, installer, FDE/LUKS2 + Argon2id deferred |
| 3 | NEXORA userland | Argon2id authentication/login, base CLI + shell, application sandbox policy foundation (Landlock + seccomp), deterministic BLAKE2b-256 `.nxp` package format + package manager, PID-1-inherited default-deny network policy | ✅ **Done for implemented scope** (2026-12-24); ⬜ FDE/LUKS2 unlock flow and installer/partitioning deferred (host lacked cryptsetup tooling) |
| 4 | Applications and updates | Application runtime and SDK, per-app sandbox profiles, signed reproducible packages, signed atomic updates with rollback, NEXORA sample application; FDE/LUKS2 + installer if tooling available | ✅ **Done for implemented scope** (2026-12-24): signed packages, app runtime/SDK, signed atomic update/rollback and sample app; ⬜ **FDE/LUKS2 + installer still deferred** (same host tooling/kernel-config constraint) |
| 5 | Desktop experience and release hardening | Graphical boot splash, graphical login, desktop shell/compositor, software rendering at 1280x720, polish, benchmark and hardware validation against the lightweight budgets; FDE/installer/production key custody | ⬜ **Planned (not started)** |

## Phase 4 deliverables (M4, verified 2026-12-24)

- `third_party/tweetnacl.lock`, `scripts/fetch-tweetnacl.sh`,
  `scripts/build-tweetnacl.sh` - pinned TweetNaCl `20140427` Ed25519 reference
  source (SHA-256 verified, public domain), compiled freestanding into
  `tweetnacl.o` in the WSL cache for guest signature verification; no custom
  cryptography.
- `scripts/build-update-keys.sh` (via `ensure_update_keys` in
  `scripts/lib.sh`) - development Ed25519 signing key in the WSL cache
  (`~/.cache/nexora-os/build/update-keys/update.key`, mode 0600, never
  committed or shipped); the public key is staged as
  `/etc/nexora/update.pub`.
- `scripts/nxp_format.py` - shared deterministic container/signature builder
  (OpenSSL Ed25519 signing at build time):
  - `NXPKG2` `.nxp`: 64-byte Ed25519 signature prefix over a body with 60-byte
    header (magic, lengths, reserved=0, file count, payload length,
    BLAKE2b-256 payload digest), metadata, sorted payload entries.
  - `NXUPD1` `.nxu`: 64-byte Ed25519 signature prefix over a body with magic,
    version and sorted package entries (filename + complete signed package).
- `scripts/build-packages.py`/`.sh` - signed reproducible package builder
  (built-in `nexora-hello` 1.0 and `--spec` JSON mode for apps/updates);
  `scripts/package-specs/nexora-hello-1.1.json` update fixture.
- `scripts/build-apps.sh`, `scripts/build-updates.py`,
  `scripts/build-updates.sh` - build the SDK sample app (welcome 1.0 and 1.1)
  and signed `nexora-update-1.1.nxu` (hello 1.1 + welcome 1.1), plus
  byte-tampered negative fixtures (`nexora-update-1.1-tampered.nxu`,
  `nexora-hello-1.0-tampered.nxp`).
- `system/include/nexora_pkgfmt.h`, `system/pkg/nexora_pkg.c` - shared signed
  package parser/verifier (pinned TweetNaCl Ed25519 + upstream BLAKE2b-256);
  `nexora-pkg verify|install|list` verifies against
  `/etc/nexora/update.pub`; tampered packages fail with
  `NEXORA-PKG: verify failed ... reason=signature`.
- `system/include/nexora_landlock.h`, `system/sandbox/nexora_sandbox.c`,
  `system/apps/nexora_app.c` (`/usr/bin/nexora-app`) - shared Landlock ruleset
  helper and per-app sandbox launcher. Profiles in `/etc/nexora/apps/<app>.conf`
  (`name=`, `exec=`, repeatable `ro=`/`rw=`, `~/` expands to `HOME`); applies
  Landlock + seccomp deny list with `no_new_privs`, creates `rw` dirs, fails
  closed (exit 126) before exec; logs
  `NEXORA-APP: policy applied app=... landlock_abi=... seccomp=1 ro=... rw=...`.
- `tools/nexora-sdk/` - SDK header `include/nexora_app.h`, `build_app.py`
  compile/audit/manifest/profile generator and `build-app.sh` wrapper;
  compiles freestanding apps and packages binary/profile/data as a signed
  `.nxp` via `build-packages.py`.
- `applications/welcome/` - NEXORA sample app (`nexora_welcome.c`, `app.json`
  1.0, `app-1.1.json` 1.1): reads its message file, confirms `/etc/nexora/users.conf`
  is denied (`EACCES`), confirms `socket(AF_INET)` is blocked (`EPERM`), writes
  per-user state atomically; verified via `nexora-app run welcome` as root and
  uid 1000.
- `system/update/nexora_update.c` (`/usr/bin/nexora-update`) - root-only
  signed atomic update tool:
  - `apply <file.nxu>` verifies bundle Ed25519 signature, embedded package
    signatures/digests and safe paths; backs up all existing targets into
    `/var/lib/nexora/updates/txn/backups`, writes a text journal, then
    atomically writes package copies to `/var/lib/nexora/packages/`, payload
    files, `/var/lib/nexora/packages.db` and
    `/var/lib/nexora/updates/state`; any failure rolls back automatically;
  - `rollback` restores backed-up files, removes newly created targets and
    clears the transaction; `status` reports active/pending/none;
  - tampered bundles fail with `NEXORA-UPDATE: error: signature verification failed`
    before any target is modified.
- `scripts/build-system.sh`, `scripts/build-rootfs.sh`, Makefile - build/audit
  `nexora-app` and `nexora-update` (linking pinned BLAKE2b + TweetNaCl
  objects with `--gc-sections`), stage `update.pub`, signed packages (hello 1.0,
  welcome 1.0) into `/var/lib/nexora/packages/`, and the signed update bundle
  plus negative fixtures into `/var/lib/nexora/updates/`.
- `tests/package_test.py` (signed NXPKG2, `m4-package-test.json`),
  `tests/update_test.py` (NXUPD1, `m4-update-test.json`),
  `tests/qemu_m4_test.py` (Secure Boot QEMU signed verify/tamper install,
  app sandbox, signed update apply/rollback, uid 1000 restrictions;
  `m4-qemu-test.json`, `m4-userland-serial.log`), Makefile targets `apps`,
  `updates`, `test-update`, `test-m4`; `make test` runs package + update +
  M2 + M3 + M4 tests.
- Documentation updated with Phase 4 truths, TweetNaCl provenance and explicit
  deferrals.

### Verified Phase 4 results (TCG, 2026-12-24)

- `tests/package_test.py`: PASS - `nexora-hello-1.0.nxp` 285 bytes, Ed25519
  signature verified, payload BLAKE2b-256
  `5362e991aaeface60c861641a42f4f33a6d3b5b2a3fb1d23de5eb2b72a3a261b`,
  byte-identical rebuilds, signature/payload tamper rejected.
- `tests/update_test.py`: PASS - `nexora-update-1.1.nxu` 10589 bytes,
  version 1.1, 2 embedded signed packages, byte-identical rebuilds,
  tampered bundle/package and wrong-key verification rejected.
- `tests/qemu_m4_test.py`: PASS in 7.9 s - signed package verification,
  tampered package (reason=signature) and bundle rejection, installs,
  sandboxed welcome 1.0 (root + uid 1000), update apply 1.1, app 1.1,
  rollback restoring 1.0 files/DB and removing 1.1 artifacts.
- `make test` regression: M2 PASS 28.4 s, M3 PASS 8.5 s, M4 PASS 7.9 s;
  `make debug` PASS 7.1 s.

## Deferred beyond Phase 4

- **Full-disk encryption (dm-crypt/LUKS2 + Argon2id)** and its unlock flow
  (still not implemented: verification host has no `cryptsetup` and apt access
  is blocked; kernel config does not yet enable dm-crypt/LUKS2; root
  filesystem remains unencrypted ext4).
- **Installer/partitioning**, single-disk layout, installer-time Argon2id
  credential enrollment and Secure Boot key enrollment.
- **Production update infrastructure**: production Ed25519 key custody/offline
  signing, update delivery channels, A/B system slots, boot-failure auto
  rollback/recovery, key rotation/revocation and dbx lifecycle. The Phase 4
  `nexora-update` transaction is signed and atomic with explicit rollback over
  the persistent rootfs using development keys.
- Full structured PE/COFF unified kernel image (UKI) with production key
  custody, MOK/Microsoft UEFI CA path, dbx revocation, recovery/rollback.
- Broader application sandbox broker/IPC mediation/resource limits, graphical
  boot splash/login, desktop shell/compositor, GUI apps and physical-hardware
  validation.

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
| Base ISO size | <= 2 GB | Phase 1: 33 MB; Phase 2/3/4: 101,042,176 bytes (~101 MB / 96 MiB, includes 64 MB ext4 root image) |
| Idle RAM (full OS) | <= 512 MB | Not measured with desktop; Phase 4 runs PID 1 + three tiny daemons + freestanding login/shell/app/update tools |
| Minimum RAM | 2 GB (4 GB recommended) | Boot/debug/M3/M4 tests use 2 GB |
| Storage | 16 GB min (32 GB recommended) | Root image is 64 MB; installer/partition layout deferred |
| Display | 1280x720 software rendering | Text fb 1280x800 verified; desktop rendering to be validated in Phase 5 |
| Security | Signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates, default-deny network, no telemetry, no custom crypto | Phase 4: signed boot/Secure Boot dev workflow + integrity lockdown + Argon2id auth/login + Landlock/seccomp sandbox with per-app profiles + Ed25519-signed NXPKG2 packages + signed NXUPD1 atomic update/rollback + inherited seccomp default-deny network; **FDE/LUKS2, installer and production key custody/A-B slots deferred**; no telemetry; no custom crypto; tracked in `docs/security.md` |

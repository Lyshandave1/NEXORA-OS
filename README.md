# NEXORA OS

NEXORA OS is an independent, lightweight Linux-based operating system built
from upstream Linux plus NEXORA-owned userspace, boot, desktop and
application code. It does not reuse an existing distribution as its base and
contains no Windows or Apple code. Windows and Apple products are used only as
high-level UX inspiration for original NEXORA design.

This repository currently contains **Phase 4 (M4) applications and updates** on
top of the verified Phases 1-3: Ed25519-signed reproducible `.nxp` packages
(`NXPKG2`), an Ed25519-signed update bundle format (`NXUPD1`) with an atomic
apply/rollback tool, a per-application sandbox profile runtime, a NEXORA SDK
and a signed sample application (`welcome`), on top of the Argon2id login,
shell, default-deny network policy, signed Secure Boot chain and persistent
NEXORA root filesystem from earlier phases.

> Phase 4 is still **text-mode only**. Full-disk encryption (dm-crypt/LUKS2 +
> Argon2id key derivation) and the installer/partitioning flow remain **not
> implemented** and are explicitly deferred (see below). The cryptographic
> update signing key is a **development key** only. A graphical boot
> splash/login, desktop and GUI apps are later phases. The OEM UEFI firmware
> logo shown before NEXORA starts is controlled by the machine firmware, not
> by the OS.

## Phase 4 (M4) status: ✅ verified

Verified on 2026-12-24 in an Ubuntu 24.04 WSL2 build environment (QEMU TCG,
OVMF Secure Boot, 2048 MB RAM, 2 vCPU):

| Item | Result |
| --- | --- |
| Host package test | `tests/package_test.py` PASS: `nexora-hello-1.0.nxp` 285 bytes, Ed25519 signature verified, BLAKE2b-256 payload digest `5362e991aaeface60c861641a42f4f33a6d3b5b2a3fb1d23de5eb2b72a3a261b`, byte-identical rebuilds, signature and payload tampering detected |
| Host update test | `tests/update_test.py` PASS: `nexora-update-1.1.nxu` 10589 bytes, `NXUPD1` version `1.1`, two embedded signed packages (`nexora-app-welcome-1.1.nxp` 10035 bytes, `nexora-hello-1.1.nxp` 401 bytes), byte-identical rebuilds, tampered bundle/package and wrong-key rejection |
| Package format (`.nxp`) | `NXPKG2`: 64-byte detached Ed25519 signature prefix (RFC 8032) over a deterministic 60-byte header + sorted payload; BLAKE2b-256 payload digest; guest verification uses pinned TweetNaCl `20140427` (public domain) and pinned upstream BLAKE2b; no custom cryptography |
| Package manager (`/usr/bin/nexora-pkg`) | `verify` checks Ed25519 signature against `/etc/nexora/update.pub` plus digest/format; root-only `install` with path allowlist and atomic writes; `list`; tampered fixture rejected with `reason=signature` |
| SDK sample app (`applications/welcome`) | Freestanding app built with `tools/nexora-sdk/build-app.sh` / `build_app.py`; signed `nexora-app-welcome-1.0.nxp` 10028 bytes, payload digest `1afce8c2947657f313471fc817c8c538d8bba2d4722c61f50cfc903d675c24ba`; installed binary/profile/message |
| App runtime (`/usr/bin/nexora-app`) | Reads root-owned `/etc/nexora/apps/<app>.conf` (`name`, `exec`, `ro`, `rw`; `~/` expands to `HOME`), creates `rw` dirs, applies Landlock ABI 7 + per-app seccomp-BPF deny list with `no_new_privs`; fails closed (exit 126) before exec |
| App sandbox verification | `nexora-app run welcome` as root and uid 1000: policy applied (`landlock_abi=7 seccomp=1 ro=2 rw=1`), `message.txt` readable, `/etc/nexora/users.conf` denied (`EACCES`), `socket(AF_INET)` blocked (`EPERM`), state written under `~/.local/share/welcome/state.txt` |
| Signed atomic updates (`/usr/bin/nexora-update`) | Root-only `apply <file.nxu>` verifies the bundle signature and every embedded package signature/digest, backs up all targets to `/var/lib/nexora/updates/txn`, atomically writes package store copies, payload files, package DB and version state; any failure rolls back; `rollback` restores previous files and removes new ones; `status` reports active/pending/none |
| Update verification | M4 QEMU test PASS in 7.9 s: tampered bundle rejected (`signature verification failed`) with no changes; bundle applied (`version=1.1 packages=2 files=6 rollback=available`); hello/changelog/version/app updated to 1.1; rollback restored 1.0 files, removed 1.1 package copies/changelog, DB restored (`rolled back files=10`); uid 1000 cannot apply or roll back updates |
| Regression | `make test` PASS: M2 Secure Boot boot test 28.4 s, M3 interactive userland test 8.5 s, M4 signed update/app test 7.9 s (TCG); `make debug` PASS 7.1 s with GDB breakpoints |
| ISO | `build/nexora.iso` signed, `101,042,176` bytes (~101 MB / 96 MiB; limit 2 GB); `build/nexora-unsigned.iso` unsigned companion for the Secure Boot negative test; kernel bzImage 3,814,400 bytes; rootfs ext4 64 MB |

Evidence is written to `build/artifacts/` (git-ignored):

- `m4-package-test.json` - signed package bytes, Ed25519 signature verification, digest, deterministic rebuild/tamper checks
- `m4-update-test.json` - update bundle structure, embedded package signatures/digests, tamper/wrong-key checks
- `m4-qemu-test.json`, `m4-userland-serial.log`, `m4-qemu.log` - M4 interactive serial transcript, checks, timings, image hashes
- `m3-userland-serial.log`, `m3-userland-test.json`, `m3-qemu.log` - Phase 3 regression evidence
- `m2-*` - Phase 2 boot/debug regression evidence (two boots, screenshot, unsigned rejection, GDB)

## Phase 3 (M3) status: ✅ verified

- Argon2id authentication/login (`root`/`nexora-dev` uid 0, `nexora`/`nexora-user`
  uid 1000 — development credentials only, never echoed on the serial console).
- Freestanding shell with built-ins and external command execution; privilege
  separation verified (`users.conf` 0600, root-only package install).
- Application sandbox foundation (`nexora-sandbox`: Landlock + stacked
  seccomp-BPF, fail-closed) and PID-1-inherited default-deny network policy
  (socket/io_uring syscalls return `EPERM`; no NIC drivers, `-nic none`).
- Deterministic BLAKE2b-256 `.nxp` package verification/install/list.

## Phase 2 (M2) status: ✅ verified

- Signed kernel EFI stub (`EFI/BOOT/BOOTX64.EFI`) with NEXORA development
  PK/KEK/db enrolled in per-run OVMF Secure Boot variables; no third-party
  bootloader; unsigned companion ISO rejected with `Access Denied`.
- Freestanding stage 1 initramfs mounts ext4 `/dev/vda`, moves
  pseudo-filesystems and switch-roots to `/sbin/nexora-init`.
- Freestanding PID 1 system manager mounts runtime filesystems, reports
  `secure-boot=1` and `lockdown=integrity`, runs `boot-report` oneshot,
  supervises `heartbeat` and `restart-probe` daemons, and persists
  `boot-count` across boots.
- Framebuffer text console screenshot verified; GDB debug test hits
  `start_kernel` and `kernel_init` breakpoints.

## What boots today

1. OVMF Secure Boot firmware verifies the signed kernel EFI stub
   `EFI/BOOT/BOOTX64.EFI` against the enrolled NEXORA development `db` key.
2. The pinned Linux `6.18.70` EFI stub (fixed built-in command line + embedded
   NEXORA stage 1 initramfs) mounts the persistent ext4 root on `/dev/vda`,
   moves pseudo-filesystems, switch-roots, and executes `/sbin/nexora-init`.
3. The NEXORA system manager mounts runtime filesystems, prints the banner,
   **installs the default-deny network seccomp-BPF filter inherited by every
   child**, runs `boot-report` and starts the daemons (`heartbeat`,
   `restart-probe`, `login`).
4. `/sbin/nexora-login` prompts on the serial console, verifies the password
   against `/etc/nexora/users.conf` with Argon2id, drops gid/uid, and executes
   `/usr/bin/nexora-sh` in the account's home directory.
5. Inside the shell:
   - `nexora-pkg verify|install|list` verifies Ed25519-signed `.nxp` packages
     against `/etc/nexora/update.pub` and installs/unpacks them;
   - `nexora-app run <app>` launches an app under its per-app Landlock +
     seccomp profile (sample `welcome`, installed by its signed `.nxp`);
   - `nexora-sandbox` applies ad-hoc Landlock + seccomp to any command;
   - root can `nexora-update apply <file.nxu>`, `nexora-update rollback` and
     `nexora-update status` for signed atomic updates with rollback.
6. On shell exit the login daemon exits and PID 1 restarts it for the next
   login, in both root and unprivileged sessions.

The signed ISO carries the root filesystem image at `/nexora/rootfs.ext4`.
The image includes signed packages in `/var/lib/nexora/packages/` (hello 1.0,
welcome 1.0), the signed update bundle and negative fixtures in
`/var/lib/nexora/updates/`, and the development Ed25519 update public key at
`/etc/nexora/update.pub`. The matching **private signing key lives only in the
WSL build cache** (`~/.cache/nexora-os/build/update-keys/update.key`, mode
0600) and is never committed to Git or copied into the ISO. Development
credentials and keys are for verification only; they are **not production
secrets**. See [docs/security.md](docs/security.md).

### Deferred from Phase 4 (explicit)

- **Full-disk encryption (dm-crypt/LUKS2 + Argon2id)**: the root filesystem is
  still an **unencrypted** ext4 image. Host verification tooling lacks
  `cryptsetup` (apt access blocked) and the kernel config does not yet enable
  dm-crypt/LUKS2; the LUKS2 unlock flow remains planned for a later phase,
  using only standard kernel dm-crypt/LUKS2 and Argon2id.
- **Installer / partitioning / key enrollment**: no single-disk USB installer,
  partition layout, installer-time Argon2id credential enrollment or Secure
  Boot key enrollment on real hardware yet.
- **A/B image switching and production update channels**: the implemented
  update transaction is a signed, journaled, atomic apply/rollback over the
  persistent root filesystem using development keys; there is no second
  system slot, network update delivery, rollback watchdog/auto-revert on boot
  failure, revocation/dbx lifecycle or production key custody.
- **Full UKI container, MOK/Microsoft UEFI CA path**, graphical splash/login/
  desktop/GUI applications and physical-hardware validation.

See [docs/architecture.md](docs/architecture.md),
[docs/security.md](docs/security.md) and [docs/roadmap.md](docs/roadmap.md).

## Quick start (WSL2)

Prerequisites: Windows with WSL2 and an Ubuntu 24.04 WSL distribution
(installed manually or with `wsl --install -d Ubuntu-24.04`). The repo may
live on the Windows filesystem (for example under `C:\Users\...`); its path
may contain spaces. Build outputs and the kernel/keys/Argon2/TweetNaCl cache
live inside the WSL ext4 filesystem.

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"

# One-time: install host build/test tools (QEMU, OVMF, GCC, xorriso, gdb,
# sbsigntool, virt-fw-vars, fakeroot, e2fsprogs, ...)
sudo bash scripts/setup-wsl.sh

make doctor          # verify the environment (incl. Secure Boot OVMF + tools)
make keys            # generate NEXORA development Secure Boot keys in WSL cache
make kernel          # download/verify Linux 6.18.70, build stage 1 + kernel image
make updates         # signed packages + SDK sample app + signed update bundle
make rootfs          # build system/userland binaries + persistent ext4 root image
make iso             # build signed build/nexora.iso + unsigned companion
make test            # package/update host tests + Secure Boot boot + M3 + M4 tests
make test-package    # only signed NXPKG2 package reproducibility/signature test
make test-update     # only signed NXUPD1 update bundle test
make test-userland   # only the interactive QEMU Phase 3 login/shell/sandbox test
make test-m4         # only the interactive QEMU Phase 4 update/app test
make debug           # Secure Boot QEMU + GDB breakpoint verification
make run             # interactive Secure Boot QEMU boot (Ctrl-A then x to quit)
```

`make iso`/`make test`/`make debug` build their dependencies automatically.
The first kernel build takes roughly three minutes on 8 cores; incremental
kernel rebuilds take seconds (the kernel still embeds a build timestamp, so
image hashes change between rebuilds, while `.nxp`/`.nxu` artifacts are
deterministic for a given development signing key).

QEMU uses KVM when it is accessible. Otherwise it falls back to TCG software
emulation, which completes the Phase 2 boot test in ~21-29 s, the M3
interactive test in ~9 s, the M4 update/app test in ~8 s and the debug test in
~4-6 s on the verification machine. Development keys are generated once in
`~/.cache/nexora-os/build/secureboot-keys/` and
`~/.cache/nexora-os/build/update-keys/`, never in the repository or ISO.
They are **development keys only**; production key custody/enrollment is a
later milestone.

Full instructions, options and troubleshooting:
[docs/build-and-test.md](docs/build-and-test.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `init/` | NEXORA-owned freestanding stage 1 init (`nexora_init.c`) embedded in initramfs |
| `system/` | NEXORA freestanding userspace: shared runtime helpers, system manager (PID 1), services, `auth/` (Argon2id passwd + login), `shell/`, `sandbox/`, `pkg/` (signed NXPKG2 manager), `apps/` (per-app profile runtime), `update/` (signed NXUPD1 atomic update/rollback) |
| `rootfs/` | NEXORA-owned root filesystem overlay (`/etc/nexora-release`, `/etc/nexora/services.conf`, probe fixtures) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `third_party/argon2.lock` | Pinned PHC Argon2 reference source, URL, SHA-256, license |
| `third_party/tweetnacl.lock` | Pinned TweetNaCl Ed25519 reference source, URLs, SHA-256, public domain |
| `tools/nexora-sdk/` | NEXORA SDK: `build_app.py` / `build-app.sh`, app manifest compiler, `include/nexora_app.h` |
| `applications/welcome/` | NEXORA sample application source and manifests (`app.json` 1.0, `app-1.1.json` update) |
| `scripts/` | WSL setup, kernel/init/Argon2/TweetNaCl/system/package/update/app/rootfs/key/ISO build, QEMU run, doctor, clean |
| `tests/` | Signed package and update host tests, Secure Boot QEMU boot test, interactive M3/M4 userland tests, GDB debug test |
| `boot/` | Notes on the implemented signed boot chain and future UKI/key management work |
| `desktop/` | Placeholder for the later graphical desktop phase |
| `docs/` | Architecture, build/test, security, roadmap and provenance docs |
| `build/` | Generated artifacts and test evidence (git-ignored) |

## Documentation

- [docs/architecture.md](docs/architecture.md) - design principles, boot flow, Phase 2/3/4 components, build data flow, budgets, limitations
- [docs/build-and-test.md](docs/build-and-test.md) - WSL2 build, Secure Boot/update signing workflow, QEMU tests, M3/M4 credentials and keys, GDB debugging, troubleshooting
- [docs/security.md](docs/security.md) - security requirements, per-requirement status, implemented hardening/auth/sandbox/update baseline, explicit gaps and non-claims
- [docs/provenance.md](docs/provenance.md) - kernel/Argon2/TweetNaCl provenance and licenses, GPL-2.0/public-domain obligations, NEXORA-owned files, third-party components
- [docs/roadmap.md](docs/roadmap.md) - phase roadmap and budgets
- [docs/README.md](docs/README.md) - documentation index

## Project license

NEXORA-owned source code, scripts, configuration and documentation in this
repository are licensed under the **Apache License, Version 2.0** (see
[LICENSE](LICENSE) and [NOTICE](NOTICE)).

Third-party components retain their respective licenses:

- **Linux kernel** (`kernel/source.lock`): `GPL-2.0-only` (see
  [docs/provenance.md](docs/provenance.md) for distribution obligations).
- **phc-winner-argon2** (`third_party/argon2.lock`): `CC0-1.0 OR Apache-2.0`.
- **TweetNaCl** (`third_party/tweetnacl.lock`): public domain
  (Ed25519 signature verification only; see
  [docs/provenance.md](docs/provenance.md)).

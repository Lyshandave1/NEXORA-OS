# NEXORA OS

NEXORA OS is an independent, lightweight Linux-based operating system built
from upstream Linux plus NEXORA-owned userspace, boot, desktop and
application code. It does not reuse an existing distribution as its base and
contains no Windows or Apple code. Windows and Apple products are used only as
high-level UX inspiration for original NEXORA design.

This repository currently contains **Phase 3 (M3) NEXORA userland** on top of
the Phase 2 Secure Boot base: freestanding Argon2id authentication and login,
a text-mode shell with base CLI utilities, a Landlock + seccomp application
sandbox policy foundation, a deterministic BLAKE2b-256 `.nxp` package format
with a root-only package installer, and a PID-1-inherited seccomp default-deny
network policy.

> Phase 3 is still **text-mode only**. Full-disk encryption (dm-crypt/LUKS2 +
> Argon2id key derivation) and the installer/partitioning flow are **not yet
> implemented** and are explicitly deferred (see below). Signed atomic updates,
> a graphical boot splash/login and desktop are later phases. The OEM UEFI
> firmware logo shown before NEXORA starts is controlled by the machine
> firmware, not by the OS.

## Phase 3 (M3) status: verified

Verified on 2026-12-24 in an Ubuntu 24.04 WSL2 build environment (QEMU TCG,
OVMF Secure Boot, 2048 MB RAM, 2 vCPU):

| Item | Result |
| --- | --- |
| Base (Phase 2 regression) | `make test` PASS: two signed boots (`boot-count=1`/`2`), services/restart supervision, framebuffer screenshot, unsigned ISO rejected (`Access Denied`) in 28.3 s |
| Kernel | Upstream Linux `6.18.70`, x86_64, plus `CONFIG_SECCOMP=y`, `CONFIG_SECCOMP_FILTER=y`, `CONFIG_SECURITY_LANDLOCK=y` |
| Argon2id auth | Pinned PHC `phc-winner-argon2` `20190702` (`CC0-1.0 OR Apache-2.0`), freestanding; Argon2id `m=16384,t=2,p=1`, 16-byte salt, 32-byte tag in standard PHC strings |
| Login (`/sbin/nexora-login`) | Serial-console login service; wrong password rejected (`NEXORA-AUTH: login failed`), correct root and unprivileged passwords accepted, passwords are not echoed |
| Privilege separation | `root` uid/gid 0; `nexora` uid/gid 1000 on `/home/nexora`; unprivileged account cannot read `/etc/nexora/users.conf` (0600) and cannot install packages (`install requires root`) |
| Shell (`/usr/bin/nexora-sh`) | Built-ins `help echo id whoami uname pwd cd ls cat mkdir rm clear exit` plus external command execution with PATH resolution and `fork`/`exec`/`wait`; exit triggers login daemon restart by PID 1 |
| Package format (`.nxp`) | Deterministic header + sorted payload entries, BLAKE2b-256 payload digest (upstream BLAKE2b from the pinned Argon2 tree); two fresh builds are byte-identical |
| Package manager (`/usr/bin/nexora-pkg`) | `verify` (digest + format checks), root-only `install` (path allowlist `/usr/...` and `/etc/nexora/...`, atomic writes, package DB `/var/lib/nexora/packages.db`), idempotent re-install, `list` |
| Application sandbox (`/usr/bin/nexora-sandbox`) | Landlock ABI 7 filesystem rules (`--ro`/`--rw`) + stacked seccomp-BPF deny list (network, modules, mount, ptrace, BPF, io_uring, ...), fail-closed, `no_new_privs` |
| Sandbox verification | Allowed fixture read succeeds; denied fixture read returns `EACCES` (13); `socket(AF_INET)` returns `EPERM` (1), for both root and unprivileged sessions |
| Default-deny network | PID 1 installs an inherited seccomp-BPF filter denying all socket/io_uring syscalls before spawning services; no NIC drivers, no IPv6/UNIX/PACKET/NETDEVICES, QEMU uses `-nic none`; unsandboxed probe also gets `EPERM` |
| Package reproducibility test | `nexora-hello-1.0.nxp` 221 bytes, BLAKE2b-256 `5362e991aaeface60c861641a42f4f33a6d3b5b2a3fb1d23de5eb2b72a3a261b`, byte-identical rebuilds, tampered byte detected |
| Interactive userland test | PASS in 8.5 s driving the QEMU serial console end-to-end (login, shell, packages, sandbox, network policy, logout/restart) |
| ISO | `build/nexora.iso` signed, 101 MB / 96 MiB (limit 2 GB); `build/nexora-unsigned.iso` unsigned companion for the Secure Boot negative test; kernel bzImage 3.8 MB |

Evidence is written to `build/artifacts/` (git-ignored):

- `m3-userland-serial.log` - full interactive serial transcript (passwords not echoed)
- `m3-userland-test.json` - pass/fail, timing, transcript entries, image hashes
- `m3-package-test.json` - package bytes, digest, deterministic/tamper checks
- `m2-*` - Phase 2 boot/debug regression evidence (two boots, screenshot, unsigned rejection, GDB)

## Phase 2 (M2) status: verified

- Signed kernel EFI stub (`EFI/BOOT/BOOTX64.EFI`) with NEXORA development
  PK/KEK/db enrolled in per-run OVMF Secure Boot variables; no third-party
  bootloader; unsigned companion ISO rejected with `Access Denied`.
- Freestanding stage 1 initramfs mounts ext4 `/dev/vda`, moves pseudo-filesystems
  and switch-roots to `/sbin/nexora-init`.
- Freestanding PID 1 system manager mounts runtime filesystems, reports
  `secure-boot=1` and `lockdown=integrity`, runs `boot-report` oneshot,
  supervises `heartbeat` and `restart-probe` daemons, and persists
  `boot-count` across boots.
- Framebuffer 1280x800 text console screenshot verified; GDB debug test hits
  `start_kernel` and `kernel_init` breakpoints (PASS in 3.7 s).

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
5. Inside the shell, `nexora-pkg` verifies/installs/repackages `.nxp` packages,
   and `nexora-sandbox` applies Landlock + seccomp to an application.
6. On shell exit the login daemon exits and PID 1 restarts it for the next
   login, in both root and unprivileged sessions.

The signed ISO carries the root filesystem image at `/nexora/rootfs.ext4`.
QEMU tests attach a private writable copy of `build/nexora-rootfs.ext4` as a
virtio-blk disk. Development credentials are compiled into that image
(`root`/`nexora-dev` uid 0, `nexora`/`nexora-user` uid 1000, fixed salts) and
are documented in [docs/security.md](docs/security.md); they are **not
production credentials**.

### Deferred from Phase 3 (explicit)

- **Full-disk encryption (dm-crypt/LUKS2 + Argon2id)**: the root filesystem is
  still an **unencrypted** ext4 image. Host tooling lacks `cryptsetup` (apt
  access blocked in the verification environment); the LUKS2 unlock flow
  remains planned for a later phase, using only standard kernel dm-crypt/LUKS2
  and Argon2id from the pinned reference library.
- **Installer / partitioning / key enrollment**: no single-disk USB installer,
  partition layout, installer-time Argon2id credential enrollment or Secure
  Boot key enrollment on real hardware yet.
- **Signed atomic updates**: signatures over packages/images and A/B update
  switching remain Phase 4; `.nxp` integrity currently uses unsigned
  BLAKE2b-256 digests.
- **Full UKI container, MOK/Microsoft UEFI CA/dbx lifecycle, production key
  custody**, graphical splash/login/desktop and physical-hardware validation.

See [docs/architecture.md](docs/architecture.md),
[docs/security.md](docs/security.md) and [docs/roadmap.md](docs/roadmap.md).

## Quick start (WSL2)

Prerequisites: Windows with WSL2 and an Ubuntu 24.04 WSL distribution
(installed manually or with `wsl --install -d Ubuntu-24.04`). The repo may
live on the Windows filesystem (for example under `C:\Users\...`); its path
may contain spaces. Build outputs and the kernel/keys/Argon2 cache live inside
the WSL ext4 filesystem.

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"

# One-time: install host build/test tools (QEMU, OVMF, GCC, xorriso, gdb,
# sbsigntool, virt-fw-vars, fakeroot, e2fsprogs, ...)
sudo bash scripts/setup-wsl.sh

make doctor     # verify the environment (incl. Secure Boot OVMF + tools)
make keys       # generate NEXORA development Secure Boot keys in WSL cache
make kernel     # download/verify Linux 6.18.70, build stage 1 + kernel image
make rootfs     # build system/userland binaries + persistent ext4 root image
make iso        # build signed build/nexora.iso + unsigned companion
make test       # package reproducibility + Secure Boot boot test + M3 userland test
make test-userland  # only the interactive QEMU login/shell/sandbox/pkg test
make debug      # Secure Boot QEMU + GDB breakpoint verification
make run        # interactive Secure Boot QEMU boot (Ctrl-A then x to quit)
```

`make iso`/`make test`/`make debug` build their dependencies automatically.
The first kernel build takes roughly three minutes on 8 cores; incremental
kernel rebuilds take seconds (the kernel still embeds a build timestamp, so
image hashes change between rebuilds).

QEMU uses KVM when it is accessible. Otherwise it falls back to TCG software
emulation, which completes the Phase 2 boot test in ~28-29 s, the M3
interactive test in ~9 s and the debug test in ~4-6 s on the verification machine.
Development keys are generated once in
`~/.cache/nexora-os/build/secureboot-keys/`, never in the repository or ISO.
They are **development keys only**; production key custody/enrollment is a
later milestone.

Full instructions, options and troubleshooting:
[docs/build-and-test.md](docs/build-and-test.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `init/` | NEXORA-owned freestanding stage 1 init (`nexora_init.c`) embedded in initramfs |
| `system/` | NEXORA freestanding userspace: shared runtime headers, system manager (PID 1), Phase 2 services, `auth/` (Argon2id passwd + login), `shell/`, `sandbox/`, `pkg/` |
| `rootfs/` | NEXORA-owned root filesystem overlay (`/etc/nexora-release`, `/etc/nexora/services.conf`, `probe-allowed`/`probe-denied` fixtures) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `third_party/argon2.lock` | Pinned PHC Argon2 reference source, URL, SHA-256, license |
| `scripts/` | WSL setup, kernel/stage 1/Argon2/system/package/rootfs/key/ISO build, QEMU run, doctor, clean |
| `tests/` | Package reproducibility test, Secure Boot QEMU boot test, interactive M3 userland test, GDB debug verification |
| `boot/` | Notes on the implemented signed boot chain and future UKI/key management work |
| `desktop/`, `applications/`, `tools/` | Placeholders for later phases |
| `docs/` | Architecture, build/test, security, roadmap and provenance docs |
| `build/` | Generated artifacts and test evidence (git-ignored) |

## Documentation

- [docs/architecture.md](docs/architecture.md) - design principles, boot flow, Phase 2/3 components, build data flow, budgets, limitations
- [docs/build-and-test.md](docs/build-and-test.md) - WSL2 build, Secure Boot workflow, QEMU tests, M3 credentials, GDB debugging, troubleshooting
- [docs/security.md](docs/security.md) - security requirements, what Phase 2/3 implements, explicit gaps and non-claims
- [docs/provenance.md](docs/provenance.md) - kernel/Argon2 provenance, verification, licensing and third-party components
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

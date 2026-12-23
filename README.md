# NEXORA OS

NEXORA OS is an independent, lightweight Linux-based operating system built
from upstream Linux plus NEXORA-owned userspace, boot, desktop and
application code. It does not reuse an existing distribution as its base and
contains no Windows or Apple code. Windows and Apple products are used only as
high-level UX inspiration for original NEXORA design.

This repository currently contains **Phase 2 (M2)**: a Secure Boot signed
UEFI boot path, a persistent NEXORA ext4 root filesystem, and a freestanding
NEXORA system manager (PID 1 after switch-root) running oneshot and
supervised daemon services. The Phase 1 stage 1 initramfs finds the root
device, mounts it, and switches root into the NEXORA userspace.

> Phase 2 is still **text-mode only**. Full-disk encryption (dm-crypt/LUKS2 +
> Argon2id), Argon2id authentication, an installer, package manager, network
> stack and desktop are later phases. The graphical boot splash and login are
> planned for Phase 5. The OEM UEFI firmware logo shown before NEXORA starts
> is controlled by the machine firmware, not by the OS.

## Phase 2 (M2) status: verified

Verified on 2026-12-23 in an Ubuntu 24.04 WSL2 build environment:

| Item | Result |
| --- | --- |
| Kernel | Upstream Linux `6.18.70` (kernel.org tarball SHA-256 verified), x86_64, hardened config incl. virtio-blk, ext4, securityfs, efivarfs, integrity lockdown |
| Stage 1 initramfs | NEXORA-owned freestanding `nexora-init` stage 1 (no libc, raw syscalls); 12 KB initramfs archive |
| Boot chain | Kernel EFI stub signed with the NEXORA `db` key (`sbsign`, `sbverify` verified); OVMF Secure Boot with NEXORA development PK/KEK/db enrolled; no third-party bootloader |
| Negative Secure Boot test | Unsigned companion ISO rejected by OVMF: `Access Denied`; never reaches NEXORA userspace |
| Persistent root filesystem | 64 MB ext4 image with root-owned NEXORA-only files; mounted at `/` from virtio-blk `/dev/vda` |
| System manager | Freestanding PID 1 after switch-root: mounts runtime filesystems, starts services, restarts exited daemons, reaps children forever |
| Services verified | Oneshot `boot-report`; daemon `heartbeat`; daemon `restart-probe` (exits once, manager reaps and restarts it, stable on attempt 2) |
| Runtime security report | `secure-boot=1`, `lockdown=integrity`, `root=/dev/vda fstype=ext4`, `boot-count=1` on first boot |
| Persistence | Second boot of the same root image reports `boot-count=2` |
| ISO | `build/nexora.iso` signed, 97 MB (limit 2 GB); `build/nexora-unsigned.iso` unsigned companion for negative tests |
| Boot test (`make test`) | PASS in ~29 s total: signed boot 1, signed boot 2, unsigned rejection; 2048 MB RAM, 2 vCPU, TCG |
| Framebuffer | 1280x800 text console rendered with banner + service/boot-report output; non-blank screenshot captured |
| GDB debug test (`make debug`) | PASS in ~4 s under Secure Boot OVMF; hardware breakpoints hit at `start_kernel` and `kernel_init` at `System.map` addresses |

Evidence is written to `build/artifacts/` (git-ignored):

- `m2-boot.png` - framebuffer screenshot after boot 1
- `m2-serial-boot1.log`, `m2-serial-boot2.log` - signed boot 1/2 serial output
- `m2-serial-unsigned.log` - unsigned ISO Secure Boot rejection log
- `m2-boot-test.json` - pass/fail, timings, marker checks, framebuffer stats, image hashes
- `m2-debug-gdb.log`, `m2-debug-serial.log`, `m2-debug-test.json` - GDB session and breakpoint results
- `m2-qemu-boot1.log`, `m2-qemu-boot2.log`, `m2-debug-qemu.log` - QEMU logs

## What boots today

1. OVMF Secure Boot firmware in QEMU verifies `EFI/BOOT/BOOTX64.EFI` from the
   El Torito FAT16 EFI image against the enrolled NEXORA `db` certificate.
2. `BOOTX64.EFI` is the pinned Linux `6.18.70` EFI stub image (with built-in
   fixed command line and embedded NEXORA stage 1 initramfs). Signing the
   kernel EFI stub directly means no third-party bootloader or boot manager.
3. Stage 1 `/init` mounts `devtmpfs`, `proc` and `sysfs`, waits for the root
   device (`/dev/vda`, overridable with `nexora.root=` on the command line),
   mounts its ext4 filesystem, moves the pseudo-filesystems, switch-roots,
   and executes `/sbin/nexora-init`.
4. The NEXORA system manager mounts runtime filesystems (`/dev`, `/proc`,
   `/sys`, tmpfs `/run` and `/tmp`, `securityfs`, `efivarfs`), prints the
   NEXORA text banner, reads `/etc/nexora/services.conf`, runs the
   `boot-report` oneshot, starts the `heartbeat` and `restart-probe` daemons,
   prints `NEXORA SYSTEM READY`, and supervises children forever.
5. The oneshot boot report increments `/var/lib/nexora/boot-count` and
   reports kernel, ext4 root, UEFI `SecureBoot=1` and kernel lockdown state
   over serial and framebuffer consoles.

The signed ISO also carries the persistent root filesystem image at
`/nexora/rootfs.ext4`. The QEMU tests attach a private writable copy of
`build/nexora-rootfs.ext4` as a virtio-blk disk. Phase 2 is **not yet a
single-disk installer**: disk partitioning, key enrollment on real hardware,
FDE, login, package manager, networking, desktop and applications are later
milestones; see [docs/architecture.md](docs/architecture.md) and
[docs/roadmap.md](docs/roadmap.md).

## Quick start (WSL2)

Prerequisites: Windows with WSL2 and an Ubuntu 24.04 WSL distribution
(installed manually or with `wsl --install -d Ubuntu-24.04`). The repo may
live on the Windows filesystem (for example under `C:\Users\...`); its path
may contain spaces. Build outputs and the kernel/keys cache live inside the
WSL ext4 filesystem.

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"

# One-time: install host build/test tools (QEMU, OVMF, GCC, xorriso, gdb,
# sbsigntool, virt-fw-vars, fakeroot, e2fsprogs, ...)
sudo bash scripts/setup-wsl.sh

make doctor     # verify the environment (incl. Secure Boot OVMF + tools)
make keys       # generate NEXORA development Secure Boot keys in WSL cache
make kernel     # download/verify Linux 6.18.70, build stage 1 + kernel image
make rootfs     # build system manager/services + persistent ext4 root image
make iso        # build signed build/nexora.iso + unsigned companion
make test       # Secure Boot QEMU boot test: 2 boots + unsigned rejection
make debug      # Secure Boot QEMU + GDB breakpoint verification
make run        # interactive Secure Boot QEMU boot (Ctrl-A then x to quit)
```

`make iso`/`make test`/`make debug` build their dependencies automatically.
The first kernel build takes roughly three minutes on 8 cores; incremental
kernel rebuilds take seconds (the kernel still embeds a build timestamp, so
image hashes change between rebuilds).

QEMU uses KVM when it is accessible. Otherwise it falls back to TCG software
emulation, which still completes the boot test in ~29 s and the debug test
in ~4 s on the verification machine. Development keys are generated once
in `~/.cache/nexora-os/build/secureboot-keys/`, never in the repository or
ISO. They are **development keys only**; production key custody/enrollment
is a later milestone.

Full instructions, options and troubleshooting:
[docs/build-and-test.md](docs/build-and-test.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `init/` | NEXORA-owned freestanding stage 1 init (`nexora_init.c`) embedded in initramfs |
| `system/` | NEXORA freestanding userspace: shared runtime header, system manager (PID 1), services |
| `rootfs/` | NEXORA-owned root filesystem overlay (`/etc/nexora-release`, `/etc/nexora/services.conf`) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `scripts/` | WSL setup, kernel/stage 1/system/rootfs/key/ISO build, QEMU run, doctor, clean |
| `tests/` | Headless Secure Boot QEMU boot test and GDB debug verification |
| `boot/` | Notes on the implemented signed boot chain and future UKI/key management work |
| `desktop/`, `applications/`, `tools/` | Placeholders for later phases |
| `docs/` | Architecture, build/test, security, roadmap and provenance docs |
| `build/` | Generated artifacts and test evidence (git-ignored) |

## Documentation

- [docs/architecture.md](docs/architecture.md) - design principles, boot flow, Phase 2 components, build data flow, budgets, limitations
- [docs/build-and-test.md](docs/build-and-test.md) - WSL2 build, Secure Boot workflow, QEMU tests, GDB debugging, troubleshooting
- [docs/security.md](docs/security.md) - security requirements, what Phase 2 implements, explicit gaps and non-claims
- [docs/provenance.md](docs/provenance.md) - kernel provenance, verification, licensing and third-party components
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

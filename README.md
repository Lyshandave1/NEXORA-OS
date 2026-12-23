# NEXORA OS

NEXORA OS is an independent, lightweight Linux-based operating system built
from upstream Linux plus NEXORA-owned userspace, boot, desktop and
application code. It does not reuse an existing distribution as its base and
contains no Windows or Apple code. Windows and Apple products are used only as
high-level UX inspiration for original NEXORA design.

This repository currently contains **Phase 1 (M1)**: a bring-up image that
boots a pinned upstream Linux kernel through UEFI into a NEXORA-owned PID 1
and prints the NEXORA startup banner on the framebuffer and serial console.

> Phase 1 is text-mode only. The graphical boot splash and login are planned
> for Phase 5. The OEM UEFI firmware logo shown before NEXORA starts is
> controlled by the machine firmware, not by the OS.

## Phase 1 (M1) status: verified

Verified on 2026-12-23 in an Ubuntu 24.04 WSL2 build environment:

| Item | Result |
| --- | --- |
| Kernel | Upstream Linux `6.18.70` (kernel.org tarball SHA-256 verified) |
| Kernel image | `bzImage` built with tracked config, EFI stub enabled |
| Initramfs | NEXORA-owned `nexora-init` (freestanding ELF64, no libc, 9,384 bytes) |
| ISO | `build/nexora.iso`, 33 MB, UEFI bootable El Torito image |
| Boot test (`make test`) | PASS in ~5 s under QEMU + OVMF, 2048 MB RAM, 2 vCPU |
| Framebuffer | 1280x800 text banner rendered, non-blank screenshot captured |
| Serial console | NEXORA banner and `NEXORA SYSTEM READY` verified |
| GDB debug test (`make debug`) | PASS, hardware breakpoints hit at `start_kernel` and `kernel_init` |

Evidence is written to `build/artifacts/` (git-ignored):

- `m1-boot.png` - framebuffer screenshot of the NEXORA banner
- `m1-serial.log`, `m1-boot-test.json` - serial output and boot test results
- `m1-debug-gdb.log`, `m1-debug-test.json` - GDB session and breakpoint results

## What boots today

1. OVMF (UEFI firmware) in QEMU boots the El Torito EFI image from `nexora.iso`.
2. `EFI/BOOT/BOOTX64.EFI` is the pinned Linux kernel's built-in EFI stub. No
   third-party bootloader or boot manager is involved in Phase 1.
3. Linux `6.18.70` starts with the built-in command line and unpacks the
   embedded NEXORA initramfs.
4. `/init` (`nexora-init`) runs as PID 1, mounts `devtmpfs`, `proc` and `sysfs`,
   reads `/etc/nexora-release`, prints the banner to the framebuffer console
   (`/dev/tty0`) and serial console (`/dev/ttyS0`), then idles forever.

There is no shell, login, package manager, installer, persistent root
filesystem, desktop, networking or application support in Phase 1. Those are
later milestones; see [docs/architecture.md](docs/architecture.md) and
[docs/roadmap.md](docs/roadmap.md).

## Quick start (WSL2)

Prerequisites: Windows with WSL2 and an Ubuntu 24.04 WSL distribution
(installed manually or with `wsl --install -d Ubuntu-24.04`). The repo may
live on the Windows filesystem (for example under `C:\Users\...`); its path
may contain spaces. Build outputs and the kernel source cache live inside the
WSL ext4 filesystem.

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"

# One-time: install host build/test tools (QEMU, OVMF, GCC, xorriso, gdb, ...)
sudo bash scripts/setup-wsl.sh

make doctor     # verify the environment
make kernel     # download (~148 MB), verify, extract and build Linux 6.18.70
make iso        # build build/nexora.iso
make test       # headless QEMU boot test + screenshot evidence
make debug      # QEMU + gdbstub breakpoint verification
make run        # interactive QEMU/OVMF boot (Ctrl-A then x to quit)
```

`make kernel` builds the freestanding init and embeds it into the kernel
image; `make iso` and `make test` do this as needed. The first kernel build
takes roughly three minutes on 8 cores; incremental rebuilds take seconds.

QEMU uses KVM when it is accessible. Otherwise it falls back to TCG software
emulation, which is still fast enough for the `make test` / `make debug`
tests (~5 s and ~4 s here). To enable KVM, make sure `/dev/kvm` exists and
your WSL user is in the `kvm` group, then restart WSL
(`wsl --terminate Ubuntu-24.04`).

Full instructions, options and troubleshooting:
[docs/build-and-test.md](docs/build-and-test.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `init/` | NEXORA-owned freestanding PID 1 (`nexora_init.c`) |
| `rootfs/` | NEXORA-owned root filesystem overlay (`/etc/nexora-release`) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `scripts/` | WSL setup, kernel/initramfs/ISO build, QEMU run, doctor, clean |
| `tests/` | Headless QEMU boot test and GDB debug verification |
| `boot/`, `system/`, `desktop/`, `applications/`, `tools/` | Placeholders for later phases |
| `docs/` | Architecture, build/test, security, roadmap and provenance docs |
| `build/` | Generated artifacts and test evidence (git-ignored) |

## Documentation

- [docs/architecture.md](docs/architecture.md) - design principles, boot flow, component map, budgets
- [docs/build-and-test.md](docs/build-and-test.md) - Phase 1 build, QEMU test, GDB debugging, troubleshooting
- [docs/security.md](docs/security.md) - security requirements, M1 baseline and planned work
- [docs/provenance.md](docs/provenance.md) - kernel provenance, verification and licensing
- [docs/roadmap.md](docs/roadmap.md) - indicative phase roadmap
- [docs/README.md](docs/README.md) - documentation index

## Project license

The NEXORA OS project license is **TBD**; no project `LICENSE` file has been
added yet. The upstream Linux kernel is licensed under GPL-2.0 (see
[docs/provenance.md](docs/provenance.md) for distribution obligations).

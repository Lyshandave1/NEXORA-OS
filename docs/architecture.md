# NEXORA OS architecture (Phase 1)

NEXORA OS is an independent Linux distribution assembled from an unmodified,
pinned upstream Linux kernel and NEXORA-owned userspace and system software.
"Independent" means the OS does not derive from Ubuntu, Debian, Fedora, Arch
or any other existing distribution: no distribution rootfs, package set,
init system or userspace source is used or shipped. Upstream Linux itself is
the only third-party runtime component in Phase 1.

## Design principles

- **Upstream Linux, pinned.** NEXORA uses a released kernel.org Linux kernel
  and tracks its resolved configuration in Git.
- **Own userspace.** PID 1 (`nexora-init`) is NEXORA source, freestanding,
  using raw Linux x86_64 system calls and no C library.
- **Lightweight first.** Target machines include dual-core x86-64 systems with
  2 GB RAM minimum (4 GB recommended), 16 GB storage minimum (32 GB
  recommended), and 1280x720 displays with software rendering.
- **Security is a hard requirement.** The product requirements are signed
  boot/UKI, Secure Boot support, full-disk encryption (dm-crypt/LUKS2 with
  Argon2id), Argon2id authentication, application sandboxing, signed atomic
  updates, default-deny networking, no telemetry, and no custom cryptography.
  Phase 1 only establishes a minimal hardened baseline; see
  [security.md](security.md).
- **Original UX.** Windows and Apple products are at most high-level
  inspiration for original NEXORA design. NEXORA does not claim `.exe` or
  macOS application compatibility and contains no Windows or Apple code.

## Target boot experience

The product boot flow is:

```
OEM UEFI firmware (firmware logo)
        |
        v
NEXORA boot splash         (graphical, planned for Phase 5)
        |
        v
NEXORA login               (planned for Phase 5)
        |
        v
NEXORA desktop + apps      (planned for later phases)
```

The first screen on real hardware is the OEM UEFI firmware logo. It is drawn
by the firmware and is **not controlled by NEXORA OS**.

Phase 1 implements only the text-mode bring-up underneath that future
experience:

```
OEM UEFI firmware (QEMU + OVMF)
        |
        v
UEFI loads EFI/BOOT/BOOTX64.EFI from the ISO's El Torito FAT16 EFI image
        |
        v
Linux 6.18.70 EFI stub (no third-party bootloader)
        |
        v
Kernel unpacks embedded NEXORA initramfs
        |
        v
/init (nexora-init, PID 1) mounts devtmpfs/proc/sysfs
        |
        v
Text banner on framebuffer /dev/tty0 and serial /dev/ttyS0
        |
        v
PID 1 idles (nanosleep loop)
```

There is no bootloader configuration, no UKI container and no Secure Boot
signing in Phase 1. Firmware loads the kernel bzImage directly as a UEFI
executable.

## Phase 1 components

### Kernel (`kernel/`)

- Pin: `kernel/source.lock` - Linux `6.18.70`, kernel.org tarball URL and
  SHA-256 `92226180b2aebb92a50e71842f84d94d032ac5bbca38adbb9fd975ddeba4c31c`.
- Seed fragment: `kernel/config/nexora-x86_64.fragment` - the human-edited
  Kconfig requests (architecture, initramfs, UEFI stub, consoles, hardening).
- Resolved config: `kernel/config/nexora-x86_64.config` - generated via
  `allnoconfig` + `olddefconfig` from the fragment and tracked in Git. It is
  machine-neutral (`CONFIG_INITRAMFS_SOURCE=""`; the build tree substitutes the
  absolute WSL cache path at build time).
- Built-in kernel command line:
  `quiet loglevel=3 console=ttyS0,115200 console=tty0 vt.global_cursor_default=0`.
- Phase 1 config includes: x86_64, SMP, built-in initramfs, ELF/script
  binfmt, EFI + EFI stub, ACPI/PCI, devtmpfs (auto-mount), procfs, sysfs,
  tmpfs, VT + framebuffer console, EFI framebuffer (`FB_EFI`), 8250 serial
  console, 8x16 font.
- Hardening baseline: no loadable modules (`CONFIG_MODULES` unset), no
  `/dev/mem` (`CONFIG_DEVMEM` unset), strict kernel RWX, CPU mitigations,
  stack protector strong, hardened usercopy, FORTIFY_SOURCE, init-on-alloc,
  `SECURITY` + `SECURITY_DMESG_RESTRICT` + Yama.
- Deliberately not enabled in Phase 1: KASLR (`CONFIG_RANDOMIZE_BASE`
  unset), so GDB breakpoint addresses are deterministic and match
  `System.map`. `tests/qemu_debug_test.py` fails explicitly if KASLR is
  turned on without updating the debugger workflow.
- Network stack, storage drivers, graphics drivers beyond the EFI
  framebuffer, and sound are not enabled in Phase 1.

### Init (`init/nexora_init.c`)

`nexora-init` is a single freestanding C file compiled with `-nostdlib`,
`-ffreestanding`, `-static`, `-fno-pie`, `-mno-red-zone` and no libc. The
build verifies:

- it is an ELF64 executable,
- it has no dynamic loader (`PT_INTERP`) and no undefined symbols,
- it is 9,384 bytes in the verified build.

At startup it mounts `devtmpfs` on `/dev`, `proc` on `/proc` and `sysfs` on
`/sys` (ignoring failures when the kernel has already mounted them), opens
`/dev/ttyS0` and `/dev/tty0`, reads `/etc/nexora-release`, and prints:

```
NEXORA OS
Independent Linux-based Operating System

Starting NEXORA userspace...
Kernel: Linux 6.18.70 x86_64
Init: nexora-init (PID 1)

NEXORA SYSTEM READY
```

The framebuffer terminal is cleared first so the banner is the only visible
content. The serial terminal is kept clean for automated verification. If
neither console opens, `nexora-init` falls back to `/dev/console`. PID 1 then
sleeps in a loop; exiting PID 1 would panic the kernel.

### Root filesystem overlay (`rootfs/`)

Phase 1 has no persistent root filesystem. `rootfs/` is copied into the
initramfs; currently it contains only `/etc/nexora-release`. The build
normalizes overlay permissions (0755 directories, 0644 files) so WSL drvfs
modes from `/mnt/c` do not leak into the image. The initramfs also contains
`/init` and empty `/dev`, `/proc`, `/sys`, `/tmp` (1777), `/run`, `/mnt`,
`/root` directories. The archive is deterministic newc with root:root
ownership.

### Image assembly (`scripts/build-iso.sh`)

- The kernel `bzImage` (with embedded initramfs) is placed as
  `EFI/BOOT/BOOTX64.EFI` on a FAT16 image. The FAT image size is the kernel
  size rounded up plus 24 MB, with a 32 MB floor (currently 32 MB, which
  dominates the ISO size).
- The EFI image is referenced from the ISO as an El Torito no-emulation boot
  image (`-e boot/efi.img -no-emul-boot -isohybrid-gpt-basdat`).
- ISO volume ID: `NEXORA_OS`. Current ISO size: 33 MB.

### Build and test tooling (`scripts/`, `tests/`)

- `scripts/lib.sh` - shared paths, OVMF discovery (pflash or combined BIOS),
  logging.
- `scripts/setup-wsl.sh` - installs host-only build/test packages via apt.
- `scripts/doctor.sh` - checks required tools, OVMF and KVM availability.
- `scripts/fetch-kernel.sh` - verified download and extraction into the WSL
  cache.
- `scripts/build-kernel.sh` - resolves/uses the config, embeds the initramfs,
  builds `bzImage` and copies `bzImage`, `System.map`, `vmlinux` and the
  normalized config to `build/kernel/`.
- `scripts/build-init.sh` - compiles the init, audits it for libc/dynamic
  dependencies, stages the overlay and writes `initramfs.cpio`.
- `scripts/build-iso.sh` - builds the FAT EFI image and hybrid UEFI ISO.
- `scripts/run-qemu.sh` - interactive QEMU/OVMF boot (`make run`).
- `scripts/clean.sh` - removes `build/`; `--all` also removes the WSL cache.
- `tests/qemu_boot_test.py` - headless OVMF boot, serial assertions,
  QEMU monitor `screendump`, framebuffer sanity check and PNG/JSON evidence.
- `tests/qemu_debug_test.py` - starts QEMU paused with `-S` and a gdbstub,
  drives GDB with `vmlinux`, sets hardware breakpoints on `start_kernel` and
  `kernel_init`, and verifies the hit addresses against `System.map`.

## Build data flow

```
kernel.org tarball (SHA-256 verified in kernel/source.lock)
        |
        v  ~/.cache/nexora-os/build/src/linux-6.18.70
kernel build (O=~/.cache/nexora-os/build/kernel-out)
        ^
        |  embedded initramfs cpio
init + rootfs overlay -> initramfs.cpio
        |
        v
build/kernel/{bzImage,System.map,vmlinux,config,*.sha256}
        |
        v
El Torito ISO (FAT16 EFI image containing BOOTX64.EFI)
        |
        v
build/nexora.iso  --->  QEMU + OVMF boot test / GDB debug test / interactive run
```

The WSL build cache is kept outside the repository and outside `/mnt/c` to
avoid path-with-spaces problems in kernel build helpers and to keep builds
fast.

## Resource budgets

| Budget | Target | Phase 1 status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | 33 MB (32 MB minimum-size FAT EFI image) |
| Kernel bzImage | - | 2.7 MB |
| Minimum RAM | 2 GB (4 GB recommended) | Boot test passes with 2048 MB QEMU RAM |
| Idle RAM | <= 512 MB (full desktop OS target) | Not measurable yet; no desktop/services exist in Phase 1 |
| Storage | 16 GB min (32 GB recommended) (full OS target) | Not applicable yet; no persistent root |
| GPU / display | 1280x720 software rendering supported | 1280x800 text framebuffer verified under QEMU stdvga + OVMF |
| CPU baseline | Dual-core x86_64 | QEMU run with 2 vCPU |

These are product targets for the complete OS. Phase 1 verifies only the
image-size and early-boot footprint (kernel + tiny initramfs); full-system
memory and storage budgets will be measured in later phases.

## Future components (not yet implemented)

| Directory | Planned responsibility |
| --- | --- |
| `boot/` | Signed boot chain, UKI-style image assembly, Secure Boot enrollment/signing workflow |
| `system/` | Service manager (future PID 1/userspace), authentication (Argon2id), storage/FDE (dm-crypt/LUKS2), update system, package manager |
| `desktop/` | Compositor, shell, boot splash and login UI (graphical UX planned from Phase 5) |
| `applications/` | NEXORA applications, SDK and sandbox policy |
| `tools/` | Developer tooling, image builders and host utilities |

None of these contain implementation code in Phase 1; each directory has a
placeholder README describing intent.

## Known limitations of Phase 1

- Text-mode bring-up only; no graphical splash, login, desktop or apps.
- Boots only via UEFI (OVMF); legacy BIOS and physical-hardware validation
  are out of scope.
- No Secure Boot enforcement, signed images, FDE or authentication yet.
- No KASLR in this config.
- Kernel has no network stack and no general storage stack; the QEMU test
  uses `-nic none` and a read-only CD-ROM.
- `make iso` / `make test` rebuild the kernel each invocation (the kernel
  timestamp/version string changes), so ISO hashes differ between builds.
  Builds are not yet bit-for-bit reproducible.
- Nothing here has been validated on physical low-end hardware; all results
  are from QEMU/OVMF on the development machine.
- WSL2 Ubuntu is build/test tooling only. No Ubuntu userland, packages or
  rootfs files are placed in the ISO.

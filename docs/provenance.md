# Provenance and licensing

## Upstream Linux kernel

- Component: Linux kernel, version **6.18.70** (upstream stable/LTS release
  from kernel.org).
- Source URL:
  `https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.70.tar.xz`
- Pinned SHA-256:
  `92226180b2aebb92a50e71842f84d94d032ac5bbca38adbb9fd975ddeba4c31c`
- Pin file: `kernel/source.lock`
- Verification: `scripts/fetch-kernel.sh` downloads the tarball, computes
  SHA-256 and refuses to extract or build on mismatch. It does not currently
  verify the kernel.org GPG signature of `sha256sums.asc`; the pinned hash is
  the trust anchor.
- Modifications to kernel source: **none**. NEXORA uses an unmodified
  upstream tree. The Phase 2/3 image embeds a NEXORA-built stage 1 initramfs
  (via `CONFIG_INITRAMFS_SOURCE`) and applies a kernel configuration; the
  Linux source code itself is not patched.

### Kernel license and distribution obligations

Linux is distributed under the GNU General Public License, version 2 only
(`GPL-2.0-only`, see `COPYING` in the Linux source tarball; note that some
individual files carry compatible permissive licenses). The NEXORA Phase 2
ISO contains the Linux kernel binary (`bzImage` / signed EFI stub) and
therefore is a distribution of a GPL-2.0 work when shared.

When distributing the ISO or kernel binaries, NEXORA must comply with
GPL-2.0, including providing the complete corresponding source code (the
pinned upstream tarball from `kernel/source.lock` plus the exact build
configuration, which is tracked in `kernel/config/nexora-x86_64.config`, the
NEXORA initramfs source and any build scripts needed) and the license text.
Kernel binary releases should be accompanied by or offer this source. Keep
the Linux `COPYING` file with any kernel source distribution. This document
is not legal advice; final distribution mechanics should be reviewed when
release packaging is built.

## NEXORA-owned components

The following files are original NEXORA OS source written for this project,
not copied from Windows, Apple, or any existing distribution:

- `init/nexora_init.c` - freestanding stage 1 init (initramfs `/init`)
- `system/auth/` - NEXORA Argon2id shims, password helper (`nexora-passwd`) and login (`nexora_login.c`)
- `system/shell/` - NEXORA base CLI/interactive shell (`nexora_sh.c`)
- `system/sandbox/` - NEXORA Landlock + seccomp launcher (`nexora_sandbox.c`) and verification probe (`nexora_probe.c`)
- `system/pkg/` - NEXORA `.nxp` package verifier/installer/manager (`nexora_pkg.c`)
- `system/include/nexora_user.h`, `system/include/nexora_argon2.h`, `system/include/nexora_seccomp.h` - freestanding runtime/console/syscall, Argon2id/PHC and seccomp-BPF helpers
- `system/manager/nexora_init.c` - freestanding NEXORA system manager (PID 1)
- `system/services/nexora_boot_report.c` - oneshot boot-report service
- `system/services/nexora_heartbeat.c` - heartbeat daemon service
- `system/services/nexora_restart_probe.c` - supervision restart probe daemon
- `rootfs/etc/nexora-release`, `rootfs/etc/nexora/services.conf`,
  `rootfs/etc/nexora/probe-allowed`, `rootfs/etc/nexora/probe-denied` - rootfs
  overlay text/config/fixtures (`/etc/nexora/users.conf` is generated at build
  time with development Argon2id hashes)
- `kernel/config/` - NEXORA kernel fragment and generated configuration
- `scripts/` - build (init, Argon2, system, packages, rootfs, keys, kernel,
  ISO), fetch, QEMU run, doctor, setup and cleanup scripts
- `tests/` - package reproducibility test, Secure Boot QEMU boot test,
  interactive M3 userland test and GDB debug test harnesses
- `Makefile`, `README.md`, `docs/`, README/placeholder files

## Build tooling (not shipped)

The build environment is an Ubuntu 24.04 WSL2 distribution obtained
separately and used only as a host toolchain: GCC/binutils, make, Kbuild
tools, QEMU/OVMF, fakeroot, e2fsprogs, xorriso, mtools, dosfstools,
sbsigntool (`sbsign`/`sbverify`), `virt-fw-vars`
(`python3-virt-firmware`), OpenSSL, Python, GDB. None of these packages, the
Ubuntu rootfs, or any host `/usr` files are copied into the ISO or the
root filesystem image. OVMF is loaded by QEMU at test time and is not part of
the ISO. The compiled kernel binary, initramfs, system binaries, ext4 root
image and signed EFI stub are outputs of the toolchain, not reuse of
distribution code.

The freestanding init, system manager and services use raw Linux x86_64
system call numbers and ABI facts; no libc headers or runtime from the host
are linked.

## Third-party components in the image

Phase 3 signed ISO contents (`build/nexora.iso`, ~101 MB / 96 MiB):

| Component | Origin | License |
| --- | --- | --- |
| Linux 6.18.70 kernel (`bzImage` as `EFI/BOOT/BOOTX64.EFI`, signed with NEXORA development db key) | kernel.org upstream | GPL-2.0-only |
| `phc-winner-argon2` `20190702` (`third_party/argon2.lock`; Argon2id linked into `nexora-passwd`/`nexora-login`, BLAKE2b linked into `nexora-pkg`) | P-H-C upstream | CC0-1.0 OR Apache-2.0 |
| `nexora-init` stage 1 + minimal initramfs overlay | NEXORA project | Apache-2.0 |
| `nexora-rootfs.ext4` containing `nexora-init` system manager + services + Phase 3 userland (`nexora-login`, `nexora-sh`, `nexora-sandbox`, `nexora-probe`, `nexora-pkg`, `nexora-passwd`) + rootfs overlay/fixtures + generated dev `users.conf` + demo `.nxp` package | NEXORA project (with linked upstream Argon2/BLAKE2b objects from the pinned tree above) | Apache-2.0 |
| FAT16 EFI image, El Torito structures, ISO metadata | generated by build scripts (mtools/xorriso) | generated data |
| `NEXORA.txt` | NEXORA project | Apache-2.0 |

Not in the ISO: Secure Boot private keys/certificates (generated into the
WSL cache `~/.cache/nexora-os/build/secureboot-keys/`), OVMF variable store
(per-run temp file), OVMF firmware. `build/nexora-unsigned.iso` is a
negative-test artifact containing the unsigned kernel EFI stub; it is not a
release image.

No Windows binaries, macOS binaries, `.exe`/`.dmg` artifacts, existing
distribution rootfs files, proprietary blobs, or third-party firmware are
included in the ISO.

## Project license

NEXORA-owned source code, scripts, configuration and documentation are
licensed under the **Apache License, Version 2.0** (`Apache-2.0`), Copyright
2026 Lyshan Dave (NEXORA OS). See the top-level [LICENSE](../LICENSE) and
[NOTICE](../NOTICE) files.

Third-party components retain their own licenses:

- The upstream Linux kernel is `GPL-2.0-only`, and its distribution
  obligations apply independently of the Apache-2.0 project license.
- `phc-winner-argon2` (pinned in `third_party/argon2.lock`) is dual-licensed
  under `CC0-1.0 OR Apache-2.0`. NEXORA links its Argon2id (auth) and
  BLAKE2b-256 (package digest) code as upstream objects built freestanding;
  no NEXORA custom cryptography replaces it.

## Phase 3 development credentials

The image contains generated development-only Argon2id account records for
`root` (`nexora-dev`) and `nexora` (`nexora-user`) with fixed public salts.
They are test fixtures, not production secrets; production credential
enrollment is deferred to the installer.

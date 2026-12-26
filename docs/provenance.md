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
  upstream tree. The Phase 2/3/4 image embeds a NEXORA-built stage 1
  initramfs (via `CONFIG_INITRAMFS_SOURCE`) and applies a kernel
  configuration; the Linux source code itself is not patched.

### Kernel license and distribution obligations

Linux is distributed under the GNU General Public License, version 2 only
(`GPL-2.0-only`, see `COPYING` in the Linux source tarball; note that some
individual files carry compatible permissive licenses). The NEXORA ISO
contains the Linux kernel binary (`bzImage` / signed EFI stub) and therefore
is a distribution of a GPL-2.0 work when shared.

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

- `init/nexora_init.c` - freestanding stage 1 init (initramfs `/init`, A/B GPT root discovery with `/EFI/NEXORA/slot.conf` boot-failure auto-rollback & recovery mode, raw ext4 & live-ISO fallback)
- `ui/` (`ui/src/tokens.ts`, `ui/src/settings.ts`, `ui/src/compiler.ts`) - Phase 8 TypeScript UI source compiled on host into signed `NXUI2` bundles (host Node.js is build tooling only and never enters the OS image)
- `system/include/nexora_uibundle.h` - freestanding `NXUI2` Ed25519 + BLAKE2b bundle verifier (pinned TweetNaCl + upstream BLAKE2b)
- `system/include/nexora_font_aa.h` & `scripts/build-fonts.py` - Pre-rasterized 8-bit anti-aliased glyph atlas (14px & 22px) generated on host via FreeType 2 from pinned upstream **Inter** (`Inter[opsz,wght].ttf`, SIL Open Font License 1.1 `OFL-1.1`, SHA-256 `29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031`)
- `system/include/nexora_font8x12.h` - original NEXORA mixed-case proportional 8x12 sans-serif glyph set (no third-party font data)
- `system/installer/nexora_install.c` - Phase 6A/10 freestanding GPT/FAT32/A-B slot/Argon2id/UEFI installer (`nexora-install`)
- `system/include/nexora_input.h` - Phase 8B freestanding Linux `evdev` non-blocking mouse/keyboard reader
- `system/services/nexora_audio.c` - Phase 11 freestanding ALSA/VirtIO-Sound, backlight, `dm-crypt`/`ptmx` status & safe-eject helper (`/usr/bin/nexora-audio`)
- `system/services/nexora_vault.c` - Phase 13 freestanding encrypted BLAKE2b Keychain vault & privacy portals tool (`/usr/bin/nexora-vault`)
- `system/net/nexora_net.c` - Phase 7 freestanding connectivity & network policy manager (`nexora-net`, Ethernet + virtual Wi-Fi `wlan0` discovery, airplane mode, per-app allowlist)
- `system/auth/` - NEXORA Argon2id shims, password helper (`nexora-passwd`) and login (`nexora_login.c`)
- `system/shell/` - NEXORA base CLI/interactive shell (`nexora_sh.c`)
- `system/sandbox/` - NEXORA Landlock + seccomp launcher (`nexora_sandbox.c`) and verification probe (`nexora_probe.c`)
- `system/pkg/` - NEXORA signed `.nxp` package verifier/installer/manager (`nexora_pkg.c`)
- `system/apps/` - NEXORA per-application sandbox profile runtime (`nexora_app.c`)
- `system/update/` - NEXORA signed atomic update/rollback tool (`nexora_update.c`)
- `system/desktop/nexora_splash.c` - NEXORA Phase 5 graphical boot splash
- `system/desktop/nexora_desktop.c` - NEXORA Phase 5 desktop shell/software compositor
- `system/include/nexora_gfx.h` - NEXORA original freestanding fbdev software renderer
- `system/include/nexora_font5x7.h` - NEXORA original 5x7 bitmap font glyph data
  (authored for this project; not copied from any third-party font)
- `system/include/nexora_user.h`, `system/include/nexora_argon2.h`,
  `system/include/nexora_seccomp.h`, `system/include/nexora_landlock.h`,
  `system/include/nexora_pkgfmt.h` - freestanding runtime/console/syscall,
  Argon2id/PHC, seccomp-BPF, Landlock and signed-container helpers
- `system/manager/nexora_init.c` - freestanding NEXORA system manager (PID 1)
- `system/services/nexora_boot_report.c` - oneshot boot-report service
- `system/services/nexora_heartbeat.c` - heartbeat daemon service
- `system/services/nexora_restart_probe.c` - supervision restart probe daemon
- `rootfs/etc/nexora-release`, `rootfs/etc/nexora/services.conf`,
  `rootfs/etc/nexora/probe-allowed`, `rootfs/etc/nexora/probe-denied` - rootfs
  overlay text/config/fixtures (`/etc/nexora/users.conf` is generated at build
  time with development Argon2id hashes)
- `tools/nexora-sdk/` - NEXORA SDK (`include/nexora_app.h`, `build_app.py`,
  `build-app.sh`) and its generated profile manifests
- `applications/welcome/` - NEXORA text-mode SDK sample application source and manifests
- `applications/notes/` - NEXORA external sandboxed GUI SDK application (`nexora_notes.c`, `app.json`) rendering `NXSURF1` over `$HOME/.local/share/nexora-ipc/` under Landlock + seccomp
- `kernel/config/` - NEXORA kernel fragment and generated configuration
- `scripts/` - build (init, Argon2, TweetNaCl, system, packages, apps,
  updates, rootfs, keys, update keys, kernel, ISO), fetch, QEMU run, doctor,
  setup and cleanup scripts; `scripts/nxp_format.py` deterministic signed
  container builder
- `tests/` - signed package and update host tests, Secure Boot QEMU boot test,
  interactive M3/M4/M5 userland/desktop tests and GDB debug test harnesses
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
image, update artifacts and signed EFI stub are outputs of the toolchain, not
reuse of distribution code.

OpenSSL is used on the host at build time to generate the development
Secure Boot keys and the development Ed25519 update key, to produce
deterministic Ed25519 signatures for packages/update bundles, and to verify
those signatures in host tests. Inside the guest, signature verification and
hashing use the pinned upstream TweetNaCl and PHC Argon2/BLAKE2b sources
compiled freestanding; no host crypto library is linked into guest binaries.

The freestanding init, system manager and services use raw Linux x86_64
system call numbers and ABI facts; no libc headers or runtime from the host
are linked.

## Physical hardware and drivers

NEXORA OS Phase 5 is verified only under QEMU/OVMF. The current image has no
third-party firmware blobs: no Wi-Fi/Bluetooth firmware, no GPU microcode
packages, no USB/SATA/NVMe/MMC/input/ACPI/audio drivers beyond the minimal
kernel core, EFI framebuffer, serial, virtio-blk and ext4. `CONFIG_MODULES` is
unset, so all built-in code is in the single signed kernel image.

Hardware enablement is planned as roadmap Phase 6A (installer/first-boot
sign-in) and Phase 6B (physical hardware drivers, physical USB installer and
per-model validation). Before shipping optional Wi-Fi/Bluetooth/Ethernet
firmware or driver blobs (roadmap Phase 9 connectivity), their licenses and
redistribution terms must be reviewed and recorded here; any new kernel
drivers remain upstream Linux (GPL-2.0-only) and userspace stays NEXORA
freestanding. No Wi-Fi/Bluetooth firmware, driver or network stack is present
in Phase 5, and no physical laptop compatibility is claimed; no 100%
compatibility across laptop brands/USB ports is guaranteed.

## Planned Brave browser (not present in Phase 5)

No browser source or binary is included in the Phase 5 image. **Brave is the
planned target browser** (roadmap Phase 7, not started); it is Chromium-based
third-party software and is **not installed, built, packaged or verified**.
If Brave is integrated later, its exact upstream source/version, SHA-256
pins, build recipe and update-signing path must be recorded here before it
enters an image, along with license/notice review for Brave, Chromium and all
bundled third-party components (including MPL-2.0 and Chromium's third-party
licenses). Integration must not copy host distribution libraries/binaries into
NEXORA and must preserve the freestanding NEXORA userspace boundary where
possible; any runtime port or compatibility layer must be documented as
NEXORA/approved third-party component provenance. No browser license or
provenance claim is made for Phase 5.

## Third-party components in the image

Phase 5 signed ISO contents (`build/nexora.iso`, 101,042,176 bytes / ~96 MiB):

| Component | Origin | License |
| --- | --- | --- |
| Linux 6.18.70 kernel (`bzImage` as `EFI/BOOT/BOOTX64.EFI`, signed with NEXORA development db key) | kernel.org upstream | GPL-2.0-only |
| `phc-winner-argon2` `20190702` (`third_party/argon2.lock`; Argon2id linked into `nexora-passwd`/`nexora-login`, BLAKE2b linked into `nexora-pkg`/`nexora-update`) | P-H-C upstream | CC0-1.0 OR Apache-2.0 |
| TweetNaCl `20140427` (`third_party/tweetnacl.lock`; Ed25519 verification linked into `nexora-pkg`/`nexora-update` from `tweetnacl.c`/`tweetnacl.h`) | tweetnacl.cr.yp.to upstream | Public domain |
| `nexora-init` stage 1 + minimal initramfs overlay | NEXORA project | Apache-2.0 |
| `nexora-rootfs.ext4` containing `nexora-init` system manager + services + Phase 3/4 userland (`nexora-login`, `nexora-sh`, `nexora-sandbox`, `nexora-probe`, `nexora-pkg`, `nexora-app`, `nexora-update`, `nexora-passwd`) + Phase 5 desktop (`nexora-splash`, `nexora-desktop`, original software renderer/font) + rootfs overlay/fixtures + generated dev `users.conf`/`session.conf` + `/etc/nexora/update.pub` + signed package/update artifacts | NEXORA project (with linked upstream Argon2/BLAKE2b and TweetNaCl objects from the pinned trees above) | Apache-2.0 |
| FAT16 EFI image, El Torito structures, ISO metadata | generated by build scripts (mtools/xorriso) | generated data |
| `NEXORA.txt` | NEXORA project | Apache-2.0 |

### TweetNaCl pin and public-domain provenance

- Component: TweetNaCl `20140427` (Ed25519 signature verification only; the
  unused keypair/randombytes code is dropped at link time with
  `--gc-sections`).
- Sources and pinned SHA-256:
  - `https://tweetnacl.cr.yp.to/20140427/tweetnacl.c` -
    `02e65bc3013ff2168983365e55906bc783c4c7e0a60d8100f17bb303a17175c4`
  - `https://tweetnacl.cr.yp.to/20140427/tweetnacl.h` -
    `43f29ad721d9927b747b0100ab4160c119e7bb180c7c98a66e4bf79d31244287`
- Pin file: `third_party/tweetnacl.lock`; verification:
  `scripts/fetch-tweetnacl.sh` downloads both files into the WSL cache and
  refuses to continue on SHA-256 mismatch; `scripts/build-tweetnacl.sh`
  compiles `tweetnacl.o` with `-ffunction-sections -fdata-sections`.
- License: **public domain** (stated by the upstream author/project at
  tweetnacl.cr.yp.to; the files themselves carry no license header in the
  20140427 release). As with the other third-party pins, the SHA-256 lock is
  the provenance anchor. No NEXORA custom cryptography replaces or wraps a
  modified algorithm.

Not in the ISO: Secure Boot private keys/certificates (generated into the
WSL cache `~/.cache/nexora-os/build/secureboot-keys/`), the development
Ed25519 update private signing key
(`~/.cache/nexora-os/build/update-keys/update.key`, mode 0600),
OVMF variable store (per-run temp file), OVMF firmware. Only the public
verification key `/etc/nexora/update.pub` is staged in the rootfs.
`build/nexora-unsigned.iso` is a negative-test artifact containing the
unsigned kernel EFI stub; it is not a release image.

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
  BLAKE2b-256 (package/update digest) code as upstream objects built
  freestanding; no NEXORA custom cryptography replaces it.
- TweetNaCl (pinned in `third_party/tweetnacl.lock`) is public domain and is
  linked as an upstream freestanding object for Ed25519 signature
  verification; no NEXORA custom cryptography replaces it.

## Phase 3/4 development credentials and keys

The image contains generated development-only Argon2id account records for
`root` (`nexora-dev`) and `nexora` (`nexora-user`) with fixed public salts.
It also contains the development Ed25519 **public** verification key
`/etc/nexora/update.pub` matching the development private signing key in the
WSL build cache. These are test fixtures, not production secrets; production
credential enrollment and production signing key custody are deferred to the
installer/release phases.

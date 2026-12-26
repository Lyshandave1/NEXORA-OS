# NEXORA OS

NEXORA OS is an independent, lightweight Linux-based operating system built
from upstream Linux plus NEXORA-owned userspace, boot, desktop and
application code. It does not reuse an existing distribution as its base and
contains no Windows or Apple code. Windows and Apple products are used only as
high-level UX inspiration for original NEXORA design.

This repository currently contains **Phases 1–6A complete** plus **QEMU-verified baselines for Phases 6B, 7, 8 and 10**: a freestanding GPT/FAT32 UEFI installer (`nexora-install`) with Argon2id user enrollment, NVMe/USB/evdev/ACPI/DRM/RTC/`pstore` kernel drivers and headless fallback, `nexora-net` connectivity & per-app policy manager (preserving default-deny seccomp-BPF), an upgraded **macOS-inspired double-buffered desktop shell** with a persistent **Settings Hub** (Light/Dark mode, 4 accents, 4 wallpapers, High Contrast, Reduced Motion), live Files browser, Calculator, System Monitor and Lock Screen, plus update anti-rollback and deterministic kernel build timestamps.

> **Honest status:** physical-hardware validation on real laptops, full-disk
> encryption (dm-crypt/LUKS2 + Argon2id), production Secure Boot/update HSM key
> custody, Wi-Fi/Bluetooth hardware radios + WPA2/WPA3 supplicant, the
> TypeScript/React embeddable JS UI runtime, external GUI app IPC, **Brave
> browser** (Phase 9), and full PE/COFF UKI + A/B slots remain **deferred**
> (see [docs/roadmap.md](docs/roadmap.md)). All tests run under QEMU/OVMF
> Secure Boot. The OEM UEFI firmware logo shown before NEXORA starts is
> controlled by the machine firmware, not by the OS.

## Current status (2026-12-25): ✅ Phases 1–6A + 6B/7/8/10 QEMU baselines verified

Verified on 2026-12-25 in an Ubuntu 24.04 WSL2 build environment (QEMU TCG,
OVMF Secure Boot, 2048 MB RAM, 2 vCPU, VGA EDID 1280x720):

| Item | Result |
| --- | --- |
| Boot splash (`/usr/libexec/nexora-splash`) | Freestanding software renderer on `/dev/fb0` (owned NEXORA 5x7 font + graphics helpers); renders gradient wallpaper, brand card, rings, progress bar and wordmark, holds 2500 ms, logs `NEXORA-SPLASH: rendered width=1280 height=720 bpp=32 logical=1280x720 render_ms=31 hold_ms=2500`; screenshot `m5-splash.png` |
| Graphical login (`/sbin/nexora-login`) | Renders `credentials`, `password`, `verifying`, `error`, `granted` states on `/dev/fb0` while keeping line-oriented serial prompts and no-echo passwords; wrong password rejected with rendered error state; correct Argon2id login drops to uid/gid 1000 and passes the already-open framebuffer as fd 3; session selected by root-owned `/etc/nexora/session.conf` (`desktop` default, `shell` variant preserved) |
| Desktop shell/compositor (`/usr/bin/nexora-desktop`) | Runs as uid 1000 using inherited fd 3; 1280x720 logical canvas centered in the fb mode; top panel, dock, status line, composited windows; built-in Welcome, Files, Terminal, Settings and About views; teal and violet themes; serial commands (`1..5`/app names, `0`/close, `t`/theme, `q`/quit); logs `NEXORA-DESKTOP: compositor ready ... uid=1000`, per-frame draw/theme/render timings, idle memory and exit summary |
| Software rendering | Original `system/include/nexora_gfx.h` + `nexora_font5x7.h`: raw fbdev ioctls + `mmap`, 16/24/32 bpp packing, gradients, rounded rects, circles, rings, text; no libc, no GPU/DRM/third-party font data |
| M5 QEMU test (`tests/qemu_m5_test.py`) | PASS in 16.3 s: splash + login + error screenshots, correct desktop login (`session=desktop`), five app views, close window, theme switch, unknown command, quit → login service restart and pixel-identical second login screen; 11 PNG screenshots at 1280x720 (921,600 nonblack pixels each, 68-84 sampled colours), distinct frame hashes, teal/violet accent pixel checks, passwords absent from serial/evidence |
| Benchmarks / budgets | Desktop ready 11.07 s after boot start under TCG; 18 render timings max 81 ms (budget 1000 ms); idle memory 48,776 kB (~47.6 MiB) used of 2,009,152 kB at desktop ready (budget <= 512 MB); signed ISO 101,042,176 bytes (~101 MB / 96 MiB; budget <= 2 GB) |
| Regression | `make test` PASS: package/update host tests, M2 Secure Boot boot test, M3 userland, M4 update/app, M5 desktop (TCG); `make debug` PASS with GDB breakpoints on the shell-session rootfs variant |
| Deferred | Installer/partitioning/first-boot sign-in (Phase 6A), FDE (dm-crypt/LUKS2 + Argon2id), physical hardware/laptop drivers (Phase 6B), production key custody, keyboard/mouse/evdev and GPU acceleration, externally sandboxed GUI apps, **functional Settings/Appearance/everyday apps (Phase 8)**, **Wi-Fi/Bluetooth/networking (Phase 9)**, Brave browser target and third-party software (Phase 7, not installed), full UKI, A/B slots |

Evidence is written to `build/artifacts/` (git-ignored):

- `m5-splash.png`, `m5-login.png`, `m5-login-error.png`, `m5-desktop-welcome.png`, `m5-desktop-files.png`, `m5-desktop-terminal.png`, `m5-desktop-settings.png`, `m5-desktop-about.png`, `m5-desktop-empty.png`, `m5-desktop-violet.png`, `m5-relogin.png` - framebuffer screenshots
- `m5-desktop-test.json`, `m5-desktop-serial.log`, `m5-qemu.log` - M5 checks, timings, memory, image hashes and serial transcript
- `m4-package-test.json`, `m4-update-test.json`, `m4-qemu-test.json`, `m4-userland-serial.log` - Phase 4 regression evidence
- `m3-userland-test.json`, `m3-userland-serial.log` - Phase 3 regression evidence
- `m2-*` - Phase 2 boot/debug regression evidence (two boots, screenshot, unsigned rejection, GDB)

## Phase 4 (M4) status: ✅ verified

- Ed25519-signed reproducible `NXPKG2` `.nxp` packages verified/installed by
  root-only `nexora-pkg` using pinned TweetNaCl `20140427` + upstream BLAKE2b.
- Per-app sandbox profiles (`nexora-app`: Landlock ABI 7 + stacked seccomp,
  fail-closed) and the NEXORA SDK with signed sample app `welcome` 1.0/1.1.
- Ed25519-signed `NXUPD1` bundles and root-only `nexora-update
  apply|rollback|status` atomic update transaction with journaled rollback.
- Verified by `tests/package_test.py`, `tests/update_test.py` and
  `tests/qemu_m4_test.py` (see [docs/roadmap.md](docs/roadmap.md)).

## What boots today

1. OVMF Secure Boot firmware verifies the signed kernel EFI stub
   `EFI/BOOT/BOOTX64.EFI` against the enrolled NEXORA development `db` key.
2. The pinned Linux `6.18.70` EFI stub (fixed built-in command line + embedded
   NEXORA stage 1 initramfs) mounts the persistent ext4 root on `/dev/vda`,
   moves pseudo-filesystems, switch-roots, and executes `/sbin/nexora-init`.
3. The NEXORA system manager mounts runtime filesystems, prints the banner,
   **installs the default-deny network seccomp-BPF filter inherited by every
   child**, runs the `boot-report` and `splash` oneshots, closes the framebuffer
   console, and starts the daemons (`heartbeat`, `restart-probe`, `login`).
4. `/sbin/nexora-login` reads `/etc/nexora/session.conf` (default `desktop`).
   In desktop mode it draws the graphical login screen on `/dev/fb0` while
   reading credentials from the serial console, verifies Argon2id, drops to
   uid 1000, and execs `/usr/bin/nexora-desktop` with the framebuffer passed as
   fd 3. Commands `1..5` (or app names) open Welcome/Files/Terminal/Settings/
   About, `0` closes the window, `t` toggles the teal/violet theme and `q`
   quits back to a restarted login service.
5. In the `shell` session variant (`build/nexora-rootfs-shell.ext4`), or if the
   framebuffer cannot be opened, the original text login/shell flow runs:
   `nexora-pkg`, `nexora-app run welcome`, `nexora-sandbox`,
   `nexora-update apply|rollback|status` and the rest of the Phase 3/4 CLI.
6. On session exit the login daemon exits and PID 1 restarts it for the next
   login.

The signed ISO carries the default desktop root filesystem image at
`/nexora/rootfs.ext4`. It includes the NEXORA binaries, signed packages in
`/var/lib/nexora/packages/` (hello 1.0, welcome 1.0), the signed update bundle
and negative fixtures in `/var/lib/nexora/updates/`, and the development
Ed25519 update public key at `/etc/nexora/update.pub`. The matching **private
signing key lives only in the WSL build cache**
(`~/.cache/nexora-os/build/update-keys/update.key`, mode 0600) and is never
committed to Git or copied into the ISO. Development credentials and keys are
for verification only; they are **not production secrets**. See
[docs/security.md](docs/security.md).

## Hardware compatibility and drivers (not implemented yet)

**NEXORA OS does not claim 100% compatibility with all laptop brands or USB
ports.** Phase 5 is verified only under QEMU/OVMF with emulated devices. The
current kernel has `CONFIG_VIRTIO_BLK=y` for the root image, `CONFIG_FB_EFI=y`
for the basic EFI framebuffer and `CONFIG_SERIAL_8250=y` for serial, but:

- **USB is not supported**: `CONFIG_USB_SUPPORT` is unset — no xHCI/EHCI/UHCI,
  USB HID or USB mass storage; USB ports/keyboards/drives will not work.
- **Laptop storage not supported**: no SATA/AHCI, NVMe, SCSI or MMC/SD drivers;
  rootfs expects virtio-blk `/dev/vda`.
- **Input not supported**: no evdev, keyboard, mouse, touchpad or HID; the
  desktop is driven over serial commands.
- **Display**: EFI framebuffer only; no DRM/GPU driver, backlight or rotation.
- **Power/ACPI**: no battery, AC, power button, thermal or watchdog drivers.
- **Audio and Wi-Fi/Bluetooth/Ethernet**: disabled.
- **No kernel modules** (`CONFIG_MODULES` unset); all support is built into one
  kernel image.
- **No real-disk installer/USB boot**; the 64 MB ext4 rootfs is embedded in
  the ISO and attached as virtio-blk in QEMU. Laptop firmware also does not
  trust the development Secure Boot keys.

Driver/hardware enablement is tracked as **Phase 6B (planned)** in
[docs/roadmap.md](docs/roadmap.md): USB controllers/HID/mass storage,
SATA/AHCI/NVMe/MMC, PCIe, evdev input, ACPI power/thermal, GPU/DRM,
module/firmware policy, Secure Boot production/MOK enrollment, FDE/LUKS2,
physical USB installer and per-model physical laptop validation, after
**Phase 6A** installer/first-boot sign-in. Realistic compatibility requires
testing each laptop model; a blanket guarantee across every brand/port is not
possible without physical hardware.

## Installed software (Phase 5 image)

The image contains NEXORA freestanding binaries (`nexora-init`, `nexora-login`,
`nexora-sh`, `nexora-sandbox`, `nexora-probe`, `nexora-pkg`, `nexora-app`,
`nexora-update`, `nexora-passwd`, `nexora-desktop`, `nexora-splash`,
`nexora-boot-report`, `nexora-heartbeat`, `nexora-restart-probe`), the built-in
desktop views compiled into `nexora-desktop` (Welcome, Files, Terminal,
Settings, About — Settings is a read-only status view), and preloaded signed
NEXORA artifacts (`nexora-hello-1.0.nxp`, `nexora-app-welcome-1.0.nxp`,
`nexora-update-1.1.nxu` plus tampered fixtures). See
[docs/roadmap.md](docs/roadmap.md) for the exact software inventory and the
full planned feature list.

**Planned but not implemented (roadmap):**
- **Phase 7** — applications and browser: **Brave is the target browser** (no
  browser is installed).
- **Phase 8** — functional **Settings** hub, **Appearance** settings
  (light/dark, accents, wallpapers, fonts, panel/dock, animations, high
  contrast), desktop shell/window management, notifications, workspaces,
  accounts/session, accessibility, locale/timezone, sound/display/power/input
  settings and real everyday system apps.
- **Phase 9** — **Wi-Fi**, **Bluetooth**, Ethernet and networking: drivers +
  firmware provenance review, network manager/DHCP/DNS/WPA2/WPA3, Wi-Fi
  scan/connect/saved networks/airplane mode, Bluetooth pairing/trusted devices,
  firewall/per-app network permissions while preserving default-deny and no
  telemetry. No Wi-Fi/Bluetooth hardware, stack or UI exists in Phase 5.

**No web browser or third-party desktop software is installed** — there is no
Brave, Chrome, Firefox, Chromium, Electron, apt, dpkg, pacman, flatpak or
snap, and no host distribution libraries. **Brave is the planned target
browser** for NEXORA OS, tracked as roadmap **Phase 7** (not started): it
needs a runtime/porting architecture for the freestanding userspace, a sandbox
profile, signed packaging/updates, input/audio/rendering support, explicit
per-app network policy and provenance/license review before it can be tested
or claimed. See the "Browser plan: Brave" section in
[docs/roadmap.md](docs/roadmap.md).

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
make rootfs          # build system/desktop binaries + desktop and shell ext4 root images
make iso             # build signed build/nexora.iso + unsigned companion
make test            # package/update host tests + Secure Boot M2/M3/M4/M5 tests
make test-package    # only signed NXPKG2 package reproducibility/signature test
make test-update     # only signed NXUPD1 update bundle test
make test-userland   # only the interactive QEMU Phase 3 login/shell/sandbox test
make test-m4         # only the interactive QEMU Phase 4 update/app test
make test-m5         # only the QEMU Phase 5 graphical desktop/software-render test
make test-m6a        # only the QEMU Phase 6A installer + installed-disk sign-in test
make test-m6b-m10    # only the QEMU Phases 6B/7/8/10 hardware, net, Settings UI & anti-rollback test
make debug           # Secure Boot QEMU + GDB breakpoint verification
make run             # interactive Secure Boot QEMU boot (Ctrl-A then x to quit)
```

`make iso`/`make test`/`make debug` build their dependencies automatically.
The first kernel build takes roughly three minutes on 8 cores; incremental
kernel rebuilds take seconds (the kernel still embeds a build timestamp, so
image hashes change between rebuilds, while `.nxp`/`.nxu` artifacts are
deterministic for a given development signing key).

QEMU uses KVM when it is accessible. Otherwise it falls back to TCG software
emulation, which completes the Phase 2 boot test in ~21-34 s, the M3
interactive test in ~9-12 s, the M4 update/app test in ~8-10 s, the M5
desktop test in ~16 s and the debug test in ~4-7 s on the verification
machine. Development keys are generated once in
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
| `system/` | NEXORA freestanding userspace: shared runtime helpers, system manager (PID 1), services, `auth/` (Argon2id passwd + login), `shell/`, `sandbox/`, `pkg/` (signed NXPKG2 manager), `apps/` (per-app profile runtime), `update/` (signed NXUPD1 atomic update/rollback), `desktop/` (software splash, desktop shell/compositor), `include/nexora_gfx.h` + `nexora_font5x7.h` (original software renderer/font) |
| `rootfs/` | NEXORA-owned root filesystem overlay (`/etc/nexora-release`, `/etc/nexora/services.conf`, probe fixtures, `session.conf` generated per variant) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `third_party/argon2.lock` | Pinned PHC Argon2 reference source, URL, SHA-256, license |
| `third_party/tweetnacl.lock` | Pinned TweetNaCl Ed25519 reference source, URLs, SHA-256, public domain |
| `tools/nexora-sdk/` | NEXORA SDK: `build_app.py` / `build-app.sh`, app manifest compiler, `include/nexora_app.h` |
| `applications/welcome/` | NEXORA sample application source and manifests (`app.json` 1.0, `app-1.1.json` update) |
| `scripts/` | WSL setup, kernel/init/Argon2/TweetNaCl/system/package/update/app/rootfs/key/ISO build, QEMU run, doctor, clean |
| `tests/` | Signed package and update host tests, Secure Boot QEMU boot test, interactive M3/M4/M5 tests, GDB debug test |
| `boot/` | Notes on the implemented signed boot chain and future UKI/key management work |
| `desktop/` | Pointer to the implemented Phase 5 desktop components in `system/desktop/` |
| `docs/` | Architecture, build/test, security, roadmap and provenance docs |
| `build/` | Generated artifacts and test evidence (git-ignored) |

## Documentation

- [docs/architecture.md](docs/architecture.md) - design principles, boot flow, Phase 2/3/4/5 components, hardware/driver support matrix, build data flow, budgets, limitations
- [docs/build-and-test.md](docs/build-and-test.md) - WSL2 build, Secure Boot/update signing workflow, QEMU tests, M3/M4/M5 credentials and keys, GDB debugging, troubleshooting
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

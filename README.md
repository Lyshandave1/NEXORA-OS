# Mawax OS

Mawax OS is an independent,
lightweight Linux-based operating system built from upstream Linux plus
owned userspace, boot, desktop and application code. It does not reuse an
existing distribution as its base and contains no Windows or Apple code.
Windows and Apple products are used only as high-level UX inspiration for
original design.

This repository currently contains **Phases 1–6A complete** plus **QEMU-verified
baselines for Phases 6B, 7/7B, 8/8B/8C, 9 (musl 1.2.5 runtime), 10–13**:
a freestanding GPT/FAT32 UEFI installer (`mawax-install`, interactive + `--batch`
+ desktop GUI wizard `APP_INSTALLER`) with Argon2id user enrollment,
NVMe/USB/evdev/ACPI/DRM/RTC/`pstore` kernel drivers, VMware guest drivers
(`vmwgfx` DRM fbdev, PVSCSI + Fusion MPT storage, `e1000`/`vmxnet3` NICs, USB
xHCI/EHCI HID) and headless fallback, an isolated freestanding **DHCPv4 + UDP
DNS + TCP HTTP/1.1 daemon** (`mawax-netd`, spawned before PID 1's default-deny
seccomp-BPF lock so userland `socket()` stays `EPERM`), **real ALSA PCM audio
playback** (`mawax-audio` driving `/dev/snd/pcmC0D0p` via raw ioctls + desktop
volume/mute sync), an **isolated `musl 1.2.5` POSIX runtime**
(`/opt/mawax-runtime/`), and a **Liquid-Glass & Ribbon-Wave desktop shell**
with persistent **Settings Hub**, live Files browser (`+ File`, `Trash`, wheel
scroll), native PPM Image Viewer (`APP_VIEWER`), Calculator keypad, multi-line
Text Editor with durable save, subprocess Terminal with command history,
Activity Monitor, Lock Screen, Control Center, Dock, Spotlight, menu-bar
dropdowns, right-click context menu, window drag/resize, ACPI backlight sync,
and real Linux `evdev` mouse/keyboard input. **All 12 `make test` suites pass.**

> **Honest status:** this is a real, bootable UEFI OS with 12/12 passing
> QEMU/OVMF Secure Boot test suites, not a finished Windows/macOS/Linux
> replacement. Full parity is not claimed. Physical-hardware validation on real
> laptops, full-disk encryption unlock UI (kernel dm-crypt primitives exist;
> Stage 1 LUKS2 unlock does not), production Secure Boot/update HSM key
> custody, Wi-Fi/Bluetooth radio firmware + WPA2/WPA3 supplicant, multi-stream
> audio mixing, GPU 3D acceleration, TLS 1.3/HTTPS client, and **Brave
> browser** (Phase 9) remain **deferred**
> (see [docs/roadmap.md](docs/roadmap.md) and the realistic v1.0 scope below).
> All automated tests run under QEMU/OVMF Secure Boot. The OEM UEFI firmware
> logo shown before Mawax OS starts is controlled by the machine firmware, not
> by the OS.

## Current status (2026-12-29): ✅ Phases 1–6A + 6B/7/8/8B/8C/10–13 + real-input interaction verified

Verified on 2026-12-29 in an Ubuntu 24.04 WSL2 build environment (QEMU TCG,
OVMF Secure Boot, 2048 MB RAM, 2 vCPU, VGA EDID 1280x720):

| Item | Result |
| --- | --- |
| Boot splash (`/usr/libexec/mawax-splash`) | Freestanding software renderer on `/dev/fb0` (owned MAWAX 5x7 font + graphics helpers); renders gradient wallpaper, brand card, rings, progress bar and wordmark, holds 2500 ms, logs `MAWAX-SPLASH: rendered width=1280 height=720 bpp=32 logical=1280x720 render_ms=31 hold_ms=2500`; screenshot `m5-splash.png` |
| Graphical login (`/sbin/mawax-login`) | Renders `credentials`, `password`, `verifying`, `error`, `granted` states on `/dev/fb0` while keeping line-oriented serial prompts and no-echo passwords; wrong password rejected with rendered error state; correct Argon2id login drops to uid/gid 1000 and passes the already-open framebuffer as fd 3; session selected by root-owned `/etc/mawax/session.conf` (`desktop` default, `shell` variant preserved) |
| Desktop shell/compositor (`/usr/bin/mawax-desktop`) | Runs as uid 1000 using inherited fd 3; 1280x720 logical canvas letterboxed onto any real framebuffer mode; top menu bar with working dropdowns, desktop widgets, Control Center, Dock, Spotlight, context menu, notifications, Quick Look, window drag + corner resize, split view, lock screen; functional Settings (editable search, categories, click/drag sliders, toggles, 8 accents, wallpapers, themes persisted to `~/.config/mawax/settings.conf`); Files (wheel scroll + scrolled-row clicks), Calculator keypad, Text Editor (typed text, durable fsync save), Terminal, Activity Monitor, External sandboxed app view; real `evdev` mouse/keyboard + serial commands (`1..5`/app names, `0`/close, `t`/theme, `l`/lock, `state`, `q`/quit); logs `MAWAX-DESKTOP: compositor ready ... uid=1000`, per-frame render timings and exit summary |
| Real-input interaction (`tests/qemu_interaction_test.py`) | PASS 50/50 checks in 43.8 s: QMP `input-send-event` → USB HID keyboard/tablet → `/dev/input/event*` → desktop. Verifies pointer calibration, dock clicks, typed Settings search + Backspace + Enter, slider click/drag, Control Center toggles/sliders, window drag + corner resize, Files wheel scrolling + scrolled-row click, right-click context menu, menu-bar dropdown action, Calculator pointer keypad (`12+3=15`), lock screen (mouse cannot unlock; wrong input rejected; typed `unlock` + Enter unlocks; Super+L re-locks), Spotlight typed query + Enter, Super+comma/W/N shortcuts, and editor typed text persisted to ext4 (verified with `e2fsck` + `debugfs`); `render_ms_max=509` |
| Software rendering | Original `system/include/mawax_gfx.h` + `mawax_font5x7.h`: raw fbdev ioctls + `mmap`, 16/24/32 bpp packing, gradients, rounded rects, circles, rings, text; no libc, no GPU/DRM/third-party font data |
| M5 QEMU test (`tests/qemu_m5_test.py`) | PASS in 19.6 s: splash + login + error screenshots, correct desktop login (`session=desktop`), five app views, close window, theme switch, unknown command, quit → login service restart and pixel-identical second login screen; 11 PNG screenshots at 1280x720 (921,600 nonblack pixels each), distinct frame hashes, teal/violet accent pixel checks, passwords absent from serial/evidence; max render 187 ms (budget 1000 ms), idle memory 46,388 kB (~45.3 MiB, budget <= 512 MB) |
| M6B–M10 / low-end QEMU tests | `tests/qemu_m6b_m10_test.py` PASS in 74.4 s (headless fallback, network policy, Phase 8 UI, settings persistence across reboot, anti-rollback; max render 204 ms). `tests/qemu_lowend_test.py` PASS in 19.7 s on 512 MB RAM / 1 vCPU / no GPU (idle 40,796 kB <= 96 MiB, max render 111 ms, Fast Lite Mode auto-enabled) |
| Regression | `make test` PASS: package/update host tests, M2 Secure Boot boot test, M3 userland, M4 update/app, M5 desktop, M6A installer, M6B–M10, low-end and real-input interaction tests; `make debug` PASS with GDB breakpoints on the shell-session rootfs variant |
| Deferred | LUKS2/FDE unlock flow (dm-crypt primitives compiled, no unlock UI/installer integration), physical laptop hardware matrix/validation, production Secure Boot & update key custody, GPU 3D/acceleration and hardware video, Wi-Fi/Bluetooth radio firmware + WPA2/WPA3 supplicant, audio output/mixing daemon, embeddable JS/React runtime, externally sandboxed GUI app IPC/broker, **Brave browser** (Phase 7, not installed), true PE/COFF UKI + HSM, full Windows/macOS/Linux application compatibility |

Evidence is written to `build/artifacts/` (git-ignored):

- `m5-splash.png`, `m5-login.png`, `m5-login-error.png`, `m5-desktop-welcome.png`, `m5-desktop-files.png`, `m5-desktop-terminal.png`, `m5-desktop-settings.png`, `m5-desktop-about.png`, `m5-desktop-empty.png`, `m5-desktop-violet.png`, `m5-relogin.png` - framebuffer screenshots
- `m5-desktop-test.json`, `m5-desktop-serial.log`, `m5-qemu.log` - M5 checks, timings, memory, image hashes and serial transcript
- `m4-package-test.json`, `m4-update-test.json`, `m4-qemu-test.json`, `m4-userland-serial.log` - Phase 4 regression evidence
- `m3-userland-test.json`, `m3-userland-serial.log` - Phase 3 regression evidence
- `m2-*` - Phase 2 boot/debug regression evidence (two boots, screenshot, unsigned rejection, GDB)

## Phase 4 (M4) status: ✅ verified

- Ed25519-signed reproducible `NXPKG2` `.nxp` packages verified/installed by
  root-only `mawax-pkg` using pinned TweetNaCl `20140427` + upstream BLAKE2b.
- Per-app sandbox profiles (`mawax-app`: Landlock ABI 7 + stacked seccomp,
  fail-closed) and the MAWAX SDK with signed sample app `welcome` 1.0/1.1.
- Ed25519-signed `NXUPD1` bundles and root-only `mawax-update
  apply|rollback|status` atomic update transaction with journaled rollback.
- Verified by `tests/package_test.py`, `tests/update_test.py` and
  `tests/qemu_m4_test.py` (see [docs/roadmap.md](docs/roadmap.md)).

## What boots today

1. OVMF Secure Boot firmware verifies the signed kernel EFI stub
   `EFI/BOOT/BOOTX64.EFI` against the enrolled MAWAX development `db` key.
2. The pinned Linux `6.18.70` EFI stub (fixed built-in command line + embedded
   MAWAX stage 1 initramfs) mounts the persistent ext4 root on `/dev/vda`,
   moves pseudo-filesystems, switch-roots, and executes `/sbin/mawax-init`.
3. The MAWAX system manager mounts runtime filesystems, prints the banner,
   **installs the default-deny network seccomp-BPF filter inherited by every
   child**, runs the `boot-report` and `splash` oneshots, closes the framebuffer
   console, and starts the daemons (`heartbeat`, `restart-probe`, `login`).
4. `/sbin/mawax-login` reads `/etc/mawax/session.conf` (default `desktop`).
   In desktop mode it draws the graphical login screen on `/dev/fb0` while
   reading credentials from the serial console, verifies Argon2id, drops to
   uid 1000, and execs `/usr/bin/mawax-desktop` with the framebuffer passed as
   fd 3. Commands `1..5` (or app names) open Welcome/Files/Terminal/Settings/
   About, `0` closes the window, `t` toggles the teal/violet theme and `q`
   quits back to a restarted login service.
5. In the `shell` session variant (`build/mawax-rootfs-shell.ext4`), or if the
   framebuffer cannot be opened, the original text login/shell flow runs:
   `mawax-pkg`, `mawax-app run welcome`, `mawax-sandbox`,
   `mawax-update apply|rollback|status` and the rest of the Phase 3/4 CLI.
6. On session exit the login daemon exits and PID 1 restarts it for the next
   login.

The signed ISO carries the default desktop root filesystem image at
`/mawax/rootfs.ext4`. It includes the MAWAX binaries, signed packages in
`/var/lib/mawax/packages/` (hello 1.0, welcome 1.0), the signed update bundle
and negative fixtures in `/var/lib/mawax/updates/`, and the development
Ed25519 update public key at `/etc/mawax/update.pub`. The matching **private
signing key lives only in the WSL build cache**
(`~/.cache/mawax-os/build/update-keys/update.key`, mode 0600) and is never
committed to Git or copied into the ISO. Development credentials and keys are
for verification only; they are **not production secrets**. See
[docs/security.md](docs/security.md).

## Hardware compatibility and drivers

**MAWAX OS does not claim 100% compatibility with all laptop brands, USB
ports or GPUs.** Everything below is compiled into one kernel image
(`CONFIG_MODULES` is unset, so no module/firmware loading surface). Automated
verification is under QEMU/OVMF; VMware Workstation/Player support is built
from the VMware guest drivers below but is not part of the automated QEMU
suite.

| Area | Built into the kernel | Honest limits |
| --- | --- | --- |
| Boot / firmware | UEFI x86_64 EFI stub, GPT, EFI vars, forced integrity lockdown | Stock Secure Boot firmware trusts only MAWAX dev keys after manual enrollment; physical laptop validation still pending |
| Storage | virtio-blk, AHCI/SATA, NVMe, LSI Logic Fusion MPT SPI/SAS, VMware PVSCSI, SD/SCSI disk, ISO9660/loop for live ISO | No software RAID, no MMC/SD card reader drivers, no encryption unlock flow yet |
| Filesystems | ext4 (rootfs), FAT/VFAT (ESP), exFAT, ISO9660/Joliet | No NTFS, btrfs, XFS, network filesystems |
| Display | DRM/KMS with `vmwgfx` + fbdev emulation (VMware SVGA), `simpledrm`, EFI framebuffer; CPU software renderer with 1280×720 logical canvas letterboxed to the real fb mode | No 2D/3D acceleration, no multi-monitor hotplug, no hardware cursor planes, no hybrid-GPU switching |
| Input | evdev (`/dev/input/event*`), USB HID keyboard/tablet/mouse via xHCI/EHCI, PS/2 keyboard/mouse, absolute-tablet pointer mapping, tty0 text fallback | No gesture touchpad driver tuning, no on-screen keyboard, no Wacom pen pressure |
| USB | xHCI + EHCI controllers, USB HID, USB mass storage, USB audio | No OHCI/UHCI (very old USB 1.1 controllers), no USB hub power policies |
| Network | virtio-net, Intel e1000/e1000e, VMware VMXNET3, cfg80211/mac80211 + `mac80211_hwsim`, Bluetooth core, netfilter/nftables foundation | No proprietary Wi-Fi/Bluetooth firmware blobs or WPA2/WPA3 supplicant; PID 1 still enforces default-deny networking |
| Audio | HDA Intel/generic, virtio-snd, USB Audio, ALSA core | No audio mixing daemon or PipeWire; desktop volume is a persisted preference, not yet audible output |
| Power / ACPI | ACPI battery, AC, button, thermal; RTC; pstore | No suspend/hibernate, no backlight control on real laptops |
| Security | Secure Boot verified boot on QEMU/OVMF, Ed25519 signed packages/updates, Landlock + seccomp-BPF default-deny sandbox, Argon2id login, integrity lockdown | Development keys only; FDE/LUKS2 unlock, TPM measured boot, production key custody, and external app sandbox broker are not complete |

### VMware Workstation / Player (experimental target)

The ISO is UEFI-only. To boot it in VMware Workstation or Player:

1. Create a VM with **Firmware: UEFI** (do not use BIOS/legacy firmware).
   **Secure Boot must be disabled** unless you have manually enrolled the
   MAWAX development `db` certificate — the stock VMware firmware does not
   trust the development key. Disabling Secure Boot still loads the EFI stub;
   the kernel keeps integrity lockdown and signed-package/update checks on.
2. Give the VM **2 vCPU and 2 GB RAM** (512 MB–1 GB works with Fast Lite Mode
   auto-enabled; rendering is CPU-only), and attach `build/mawax.iso` to the
   CD/DVD drive with **Connect at power on**.
3. Disk: SATA/AHCI, NVMe, LSI Logic SCSI and VMware PVSCSI controllers are all
   built in. **With no usable disk** the kernel mounts the live rootfs from
   the ISO into RAM: the desktop works (log in graphically as
   `mawax` / `mawax-user`), but changes are lost on reboot. **To install**,
   attach a ≥512 MB virtual disk, add a VMware **Serial Port** (needed to
   drive the text installer/shell; tests use a Unix socket, VMware's Windows
   host UI typically exposes a named pipe or file), log in at the serial prompt
   as `root` / `mawax-dev` (live installer shell) and run `mawax-install`,
   then reboot from the disk.
4. Log in on the graphical login screen with the mouse and keyboard (evdev):
   the default desktop image credentials are `mawax` / `mawax-user`
   (development credentials only; change them with `mawax-install` or
   `mawax-passwd`). The serial `mawax login:`/`Password:` prompts remain
   active for automation and text-mode recovery.
5. If the VM window is not 1280×720, the desktop still renders on a 1280×720
   logical canvas and letterboxes/scales it; set the SVGA resolution to
   1280×720 in VM settings for pixel-perfect output.

Known VMware limits: no drag-and-drop/host clipboard sharing, no 3D
acceleration, no automatic guest-resolution resize (`vmwgfx` exposes the
configured SVGA mode), no VMware Tools integration, and installation still
requires the text installer path above.

### Mawax OS v1.0 — realistic scope

"100% like Windows/macOS/Linux" across every app, driver and laptop is not an
achievable one-pass target for a hobby OS. A defensible **v1.0** means:

- **In scope (must work every release):** UEFI boot on QEMU/OVMF Secure Boot
  and VMware UEFI; ext4 persistent root; installer + account setup
  (text-mode installer works today; graphical installer is roadmap work);
  Argon2id login; real mouse/keyboard desktop with working window management,
  dock, Control Center, editable persistent Settings, Files, built-in
  Terminal view, Calculator, Text Editor with save, Activity Monitor, lock
  screen, Spotlight, screenshot, keyboard shortcuts; signed
  package/update verification; default-deny network policy; automated
  regression tests including real-input QMP interaction; settings persisted
  across reboot and editor saves flushed durably to ext4.
- **In scope (honest availability):** VM display, storage, USB HID, serial,
  RTC, ACPI power reporting; drivers compiled in for common VMware/QEMU
  hardware; features that need firmware/daemons we do not ship (Wi-Fi radios,
  audio output, Bluetooth pairing, suspend, FDE unlock) must be hidden or
  visibly marked unavailable rather than shown as fake toggles.
- **Explicitly not v1.0:** running Windows/macOS/Linux binaries or installers,
  Brave/Chromium browser, app store ecosystem, GPU acceleration, full
  hardware compatibility matrix, physical-laptop battery/suspend polish,
  multi-user admin UI, network file sharing, printing, TPM measured boot.

Anything beyond that is tracked in [docs/roadmap.md](docs/roadmap.md).

## Installed software (Phase 5 image)

The image contains MAWAX freestanding binaries (`mawax-init`, `mawax-login`,
`mawax-sh`, `mawax-sandbox`, `mawax-probe`, `mawax-pkg`, `mawax-app`,
`mawax-update`, `mawax-passwd`, `mawax-desktop`, `mawax-splash`,
`mawax-boot-report`, `mawax-heartbeat`, `mawax-restart-probe`), the built-in
desktop apps compiled into `mawax-desktop` (Welcome, Files, Terminal, System
Settings, Activity Monitor/About, Calculator, Text Editor, external sandboxed
app view) with working mouse/keyboard interaction as described above, and
preloaded signed MAWAX artifacts (`mawax-hello-1.0.nxp`,
`mawax-app-welcome-1.0.nxp`, `mawax-update-1.1.nxu` plus tampered
fixtures). See [docs/roadmap.md](docs/roadmap.md) for the exact software
inventory and the full planned feature list.

**Still planned / partial (roadmap):**
- **Phase 7** — applications and browser: **Brave is the target browser** (no
  browser is installed).
- **Phase 8** — baseline Settings/Settings persistence, desktop shell,
  Spotlight, Quick Look, notifications, context menus and real evdev input
  exist; still missing: embeddable JS/React runtime, external GUI app IPC/broker
  runtime in daily use, accounts/session management UI, full accessibility
  (screen reader, magnifier, sticky keys), locale/timezone UI, and broader
  everyday apps.
- **Phase 9** — **Wi-Fi**, **Bluetooth**, Ethernet and networking: drivers +
  firmware provenance review, network manager/DHCP/DNS/WPA2/WPA3, Wi-Fi
  scan/connect/saved networks/airplane mode, Bluetooth pairing/trusted devices,
  firewall/per-app network permissions while preserving default-deny and no
  telemetry. Kernel stacks and a baseline policy manager exist, but no real
  Wi-Fi/Bluetooth radio firmware, WPA supplicant or functional desktop
  network controls are shipped yet; Control Center Wi-Fi/Bluetooth pills are
  local preference toggles, not radio drivers.

**No web browser or third-party desktop software is installed** — there is no
Brave, Chrome, Firefox, Chromium, Electron, apt, dpkg, pacman, flatpak or
snap, and no host distribution libraries. **Brave is the planned target
browser** for MAWAX OS, tracked as roadmap **Phase 7** (not started): it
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
cd "/mnt/c/Users/Dave/Documents/Projects/MAWAX OS"

# One-time: install host build/test tools (QEMU, OVMF, GCC, xorriso, gdb,
# sbsigntool, virt-fw-vars, fakeroot, e2fsprogs, ...)
sudo bash scripts/setup-wsl.sh

make doctor          # verify the environment (incl. Secure Boot OVMF + tools)
make keys            # generate MAWAX development Secure Boot keys in WSL cache
make kernel          # download/verify Linux 6.18.70, build stage 1 + kernel image
make updates         # signed packages + SDK sample app + signed update bundle
make rootfs          # build system/desktop binaries + desktop and shell ext4 root images
make iso             # build signed build/mawax.iso + unsigned companion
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
`~/.cache/mawax-os/build/secureboot-keys/` and
`~/.cache/mawax-os/build/update-keys/`, never in the repository or ISO.
They are **development keys only**; production key custody/enrollment is a
later milestone.

Full instructions, options and troubleshooting:
[docs/build-and-test.md](docs/build-and-test.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `init/` | MAWAX-owned freestanding stage 1 init (`mawax_init.c`) embedded in initramfs |
| `system/` | MAWAX freestanding userspace: shared runtime helpers, system manager (PID 1), services, `auth/` (Argon2id passwd + login), `shell/`, `sandbox/`, `pkg/` (signed NXPKG2 manager), `apps/` (per-app profile runtime), `update/` (signed NXUPD1 atomic update/rollback), `desktop/` (software splash, desktop shell/compositor), `include/mawax_gfx.h` + `mawax_font5x7.h` (original software renderer/font) |
| `rootfs/` | MAWAX-owned root filesystem overlay (`/etc/mawax-release`, `/etc/mawax/services.conf`, probe fixtures, `session.conf` generated per variant) |
| `kernel/source.lock` | Pinned upstream Linux version, URL and SHA-256 |
| `kernel/config/` | Kernel fragment plus resolved, tracked x86_64 config |
| `third_party/argon2.lock` | Pinned PHC Argon2 reference source, URL, SHA-256, license |
| `third_party/tweetnacl.lock` | Pinned TweetNaCl Ed25519 reference source, URLs, SHA-256, public domain |
| `tools/mawax-sdk/` | MAWAX SDK: `build_app.py` / `build-app.sh`, app manifest compiler, `include/mawax_app.h` |
| `applications/welcome/` | MAWAX sample application source and manifests (`app.json` 1.0, `app-1.1.json` update) |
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
- [docs/provenance.md](docs/provenance.md) - kernel/Argon2/TweetNaCl provenance and licenses, GPL-2.0/public-domain obligations, MAWAX-owned files, third-party components
- [docs/roadmap.md](docs/roadmap.md) - phase roadmap and budgets
- [docs/README.md](docs/README.md) - documentation index

## Project license

MAWAX-owned source code, scripts, configuration and documentation in this
repository are licensed under the **Apache License, Version 2.0** (see
[LICENSE](LICENSE) and [NOTICE](NOTICE)).

Third-party components retain their respective licenses:

- **Linux kernel** (`kernel/source.lock`): `GPL-2.0-only` (see
  [docs/provenance.md](docs/provenance.md) for distribution obligations).
- **phc-winner-argon2** (`third_party/argon2.lock`): `CC0-1.0 OR Apache-2.0`.
- **TweetNaCl** (`third_party/tweetnacl.lock`): public domain
  (Ed25519 signature verification only; see
  [docs/provenance.md](docs/provenance.md)).

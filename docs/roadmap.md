# NEXORA OS roadmap

This roadmap is the complete, honest engineering plan for NEXORA OS.

- **Current verified foundation (~10–15% of a full commercial daily-driver OS like Windows or macOS):** Phases 1–6A are complete in QEMU, and QEMU baselines are verified for Phases 6B, 7, 8, and 10 (Secure Boot signed EFI stub, A/B GPT installer with auto-rollback, Argon2id auth, Landlock + seccomp sandboxing, signed packages/updates with anti-rollback, TypeScript-compiled signed `NXUI2` bundle, Liquid-Glass software renderer, virtual `wlan0`, and external sandboxed GUI app IPC `notes`).
- **Remaining daily-driver parity gap (~85–90%):** Real `evdev` mouse/keyboard interaction, draggable/resizable 60 FPS multi-window compositing, anti-aliased vector typography & icons, clickable macOS-grade Menu Bar/Context Menus/Spotlight/Notifications/Quick Look/Workspaces/Clipboard, real internet stack (DHCP, DNS/DoH, WPA2/WPA3, BlueZ, TLS 1.3, firewall, NTP, VPN), audio/multimedia/USB automount/backlight/power, full daily-driver apps (Files CRUD/Trash, PTY Terminal, Code/Text Editor, Media/PDF, Disk Utility, Activity Monitor, Software Center), multi-user/Keychain/portals/FDE-LUKS2, isolated third-party runtime + Brave browser, true PE/COFF UKI, production HSM key custody, and physical laptop hardware validation.

All UI work is governed by [docs/ui-design-system.md](ui-design-system.md) (3-layer design tokens, WCAG 2.2 AA contrast, desktop HIG rules, plain copywriting, and strict **Anti-AI-Slop** quality gates).

Complete phase map:

- **Cross-phase quality bar** - 100% working/secured/optimized shipped features, CPU-only software-rendering compatibility, broad x86_64 UEFI hardware coverage, and original handcrafted UI (zero AI-slop)
- **Phase 6A** - installer and first-boot sign-in (QEMU acceptance complete)
- **Phase 6B** - physical hardware enablement, real-laptop install/sign-in flow, GPU-less/integrated-graphics support, local-only diagnostics and per-model validation
- **Phase 7 & 7B** - connectivity & full internet stack: Ethernet, virtual & physical Wi-Fi (`cfg80211`/`mac80211`, WPA2/WPA3), Bluetooth (BlueZ/HCI/A2DP/HID), DHCPv4/v6, DNS (DoH/DoT), per-app firewall (`nftables`), TLS 1.3 + Mozilla Root CA store, NTP/NTS time sync, VPN (WireGuard) & proxy
- **Phase 8, 8B & 8C** - Settings hub, TypeScript 3-layer design tokens (`NXUI`), **real `evdev` mouse/keyboard**, **60 FPS multi-window compositor** (drag/resize/snap/fullscreen), **anti-aliased TrueType vector fonts & crisp icons**, **Anti-AI-Slop UI overhaul**, clickable Menu Bar dropdowns, right-click Context Menus, Spotlight Search, Notification Center, Quick Look, Workspaces/Mission Control, Clipboard & Drag-and-Drop IPC
- **Phase 9** - isolated third-party runtime/libc boundary, **Brave browser**, and signed remote update/package channels
- **Phase 10** - baseline release hardening, A/B root slots + boot-failure auto-rollback + recovery mode, update anti-rollback, reproducible kernel metadata, optional KASLR
- **Phase 11** - audio subsystem (ALSA/VirtIO-Sound/HDA/PipeWire), image/audio/video decoders, USB automount & safe eject, ACPI backlight, battery/suspend/hibernate, webcam & printing
- **Phase 12** - real daily-driver built-in apps: Files (CRUD/Trash/tabs/views/archives), PTY Terminal (VT100/ANSI/scrollback/tabs), Text & Code Editor, Image/Media/PDF Viewers, Screenshot/Recorder, Disk Utility, live Activity Monitor, and Graphical Software Center / Updater
- **Phase 13** - multi-user management, encrypted Keychain / Credential Vault, admin elevation & sandboxed privacy portals, and Full-Disk Encryption (**LUKS2 / dm-crypt + Argon2id** + optional TPM 2.0)
- **Phase 14** - physical x86_64 UEFI hardware matrix, true multi-section PE/COFF UKI (`systemd-stub`/`ukify`), production HSM Secure Boot key custody, power-loss crash-consistency testing, reproducible full-image builds, and 1.0 GPL-2.0 / security audit

## Product goals and acceptance bar (targets, not Phase 5 claims)

The finished NEXORA OS is intended to be fully functional, secure by default,
lightweight and optimized, broadly compatible, and visually polished. Phase 5
is a QEMU-only development milestone and does not meet these targets yet.

- **100% working functionality (definition of done):** every shipped menu,
  button, setting, app, installer step, update/rollback path, recovery action
  and network action must be implemented end-to-end with automated QEMU tests
  and physical-hardware evidence where applicable. No placeholder controls,
  dead buttons, fake toggles or "coming soon" items in a shipped feature; every
  setting persists across reboot; errors are explicit and recoverable.
- **Security by default:** all hard security requirements are enforced, not
  optional toggles: signed boot/UKI with Secure Boot production key path,
  FDE/LUKS2 + Argon2id, Argon2id login/accounts, least-privilege services,
  Landlock + seccomp sandbox for external apps, signed reproducible packages
  and signed atomic updates with rollback/anti-rollback, default-deny firewall
  with explicit per-app network rules, no telemetry, no custom cryptography,
  secrets never plaintext-logged, and a working screen lock/secure session.
  Security exceptions must be documented and tested, never silently bypassed.
- **Optimized and lightweight:** stay responsive on a dual-core x86_64 system
  with 2 GB RAM (4 GB recommended) and 1280×720 rendering; idle RAM ≤ 512 MB,
  ISO ≤ 2 GB, minimal background services, fast boot/login/app launch, and
  measured frame/update times. CPU-only software rendering is a first-class
  path; animations must be lightweight and degrade gracefully on slow systems
  (reduced-motion option).
- **Compatibility target (honest scope):** target maximum practical
  compatibility across the supported x86_64 UEFI hardware class—laptops,
  desktops, mini-PCs and VMs—including systems with integrated CPU graphics
  only, systems with no GPU acceleration, and software-rendered framebuffers.
  Integrated-only graphics (Intel/AMD CPU iGPU) and pure CPU software rendering
  must work for the desktop; a machine with literally no display adapter cannot
  display a GUI and must fall back to serial/headless mode. "100% compatible
  with every PC" cannot be guaranteed without testing each machine; 100% means
  100% of the documented, tested support matrix, with unsupported models
  reported honestly. 32-bit x86, ARM and legacy-BIOS-only ports are separate
  projects unless explicitly added.
- **macOS-inspired, original UI/UX:** elegant, calm, polished desktop inspired
  by macOS principles (clear top bar, dock/launcher, unified Settings,
  consistent spacing/typography/iconography, rounded window chrome, subtle
  depth and motion, light/dark and accent themes, refined lock/login/installer
  flows). The design must remain original NEXORA work: no Apple code, fonts,
  icons, wallpapers, sounds, trademarks or macOS apps are copied or emulated;
  it must run well with software rendering and scale from 1280×720 upward.
  The planned Phase 8 UI source stack is **TypeScript** (with React/TSX as the
  planned component layer rendered by a custom native renderer and budget-gated)
  running on an approved sandboxed embeddable JS engine—never Node.js/Electron
  or a full browser as the OS shell.
- **Graceful degradation:** when hardware is absent or unsupported (no GPU
  acceleration, no audio device, no Wi-Fi/Bluetooth, no battery, no touchpad),
  the system and UI stay usable, expose clear unavailable/disabled states and
  never hang or crash; serial/headless access remains available.
- **Evidence before claims:** each checkbox is marked done only after tests
  pass and measured evidence is recorded; documented non-claims stay in place
  until physical-hardware or feature-specific evidence exists.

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
- [x] **Phase 5 (M5) - Desktop experience** - complete for implemented scope (2026-12-25)
  - [x] Graphical boot splash, graphical Argon2id login screen, desktop shell/compositor
  - [x] Freestanding software rendering at 1280x720 + built-in desktop apps
  - [x] Benchmarks + QEMU validation against lightweight budgets (idle RAM, ISO size)
  - [x] M5 test + full regression + documentation
  - [ ] Physical-hardware validation, laptop/USB/storage/input/GPU drivers *(deferred to Phase 6A/6B)*
  - [ ] FDE/installer/production key custody *(installer Phase 6A; FDE and production key custody Phase 6B)*
  - [ ] Functional Settings/Appearance, Wi-Fi, Bluetooth and everyday system apps *(deferred to Phase 7/8)*
  - [ ] Externally sandboxed GUI apps and third-party software *(IPC/broker Phase 8; browser target Brave in Phase 9)*
- [x] **Phase 6A - Installer and first-boot sign-in (QEMU acceptance first)** - complete (2026-12-25)
  - [x] Installer program/app carried by the NEXORA ISO: select target disk, confirm, create GPT partition layout (EFI system partition + ext4 root partition) and format
  - [x] Install signed kernel EFI stub (`EFI/BOOT/BOOTX64.EFI`) to the ESP, write the NEXORA root filesystem to the root partition, and create the UEFI boot entry
  - [x] Installer-time account setup: prompt for username and password, generate the Argon2id record for the new account (replace fixed development credentials)
  - [x] Reboot from the installed disk into splash → graphical login → desktop; verify data/login persistence across a second boot
  - [x] Automated QEMU acceptance test: boot ISO, install to a blank virtual disk, detach/remove ISO, boot from installed disk, reject wrong password, sign in, reach desktop, reboot again
  - [x] Update initramfs/root discovery as needed for an installed partition layout; keep the existing live ISO/QEMU flows working
- [x] **Phase 6B - Physical hardware enablement (QEMU controller/headless baseline)** - partial (2026-12-25: QEMU-verifiable drivers & headless fallback verified; physical-laptop matrix, FDE/LUKS2 & production Secure Boot deferred)
  - [x] USB stack (kernel): xHCI/EHCI controllers, USB HID keyboard/mouse, USB mass storage (verified in QEMU `qemu-xhci` + `usb-kbd` + `usb-tablet`)
  - [x] Storage drivers (kernel): SATA/AHCI, NVMe, SCSI disk (`CONFIG_BLK_DEV_NVME`, `CONFIG_SATA_AHCI`, `CONFIG_BLK_DEV_SD`; NVMe verified in QEMU + stage 1 `/dev/nvme0n1p2` discovery)
  - [x] Input stack (kernel): `evdev`, keyboard, mouse, HID (`CONFIG_INPUT_EVDEV=y`, `/dev/input/event*` verified in QEMU)
  - [x] ACPI power/platform (kernel): battery, AC adapter, power button, thermal (`CONFIG_ACPI_BATTERY/AC/BUTTON/THERMAL=y`)
  - [x] Display, CPU-only graphics and headless fallback: `CONFIG_DRM`/`CONFIG_DRM_SIMPLEDRM` + EFI framebuffer + verified headless/no-display fallback (`-vga none` -> `hw display=headless` -> text session)
  - [x] Local-only logging and crash diagnostics: persistent bounded `/var/log/nexora-boot.log` + `CONFIG_PSTORE`/`CONFIG_PSTORE_CONSOLE` + hardware RTC (`CONFIG_RTC_CLASS`/`CONFIG_RTC_DRV_CMOS`)
  - [ ] Physical-hardware reference-laptop acceptance gate, per-model support matrix, FDE/LUKS2 + Argon2id, and production Secure Boot key custody *(deferred — requires physical hardware & `cryptsetup` tooling)*
- [x] **Phase 7 - Connectivity: networking foundation, virtual Wi-Fi/BT & policy (QEMU baseline)** - partial (2026-12-25: Ethernet drivers, virtual Wi-Fi `wlan0` via `cfg80211`/`mac80211`/`mac80211_hwsim`, Bluetooth core `CONFIG_BT`, `nexora-net`, Root CA anchor, RTC, airplane mode & per-app policy verified in QEMU; physical wireless firmware blobs & WPA2/WPA3 supplicant deferred)
  - [x] Ethernet NIC kernel drivers (`CONFIG_NETDEVICES`, `CONFIG_VIRTIO_NET`, `CONFIG_E1000E`) + freestanding `/usr/bin/nexora-net` interface discovery, airplane mode, and persistent per-app network policy (`/etc/nexora/network.conf`) while preserving PID 1 default-deny seccomp-BPF (`EPERM`) and zero telemetry
  - [x] Upstream wireless & Bluetooth kernel subsystems (`CONFIG_RFKILL`, `CONFIG_WIRELESS`, `CONFIG_CFG80211`, `CONFIG_MAC80211`, `CONFIG_WLAN`, `CONFIG_MAC80211_HWSIM`, `CONFIG_BT`) verified in QEMU (`wlan0` exposed -> `wifi=available` without proprietary blobs; graceful `bluetooth=unavailable` when no BT controller is attached)
  - [x] Root CA trust store anchor (`/etc/nexora/certs/ca-bundle.crt`) and hardware RTC (`/sys/class/rtc/rtc0`) reporting
  - [ ] Physical wireless NIC firmware provenance review, DHCP/DNS/WPA2/WPA3 supplicant, and real-hardware Wi-Fi/Bluetooth testing *(deferred)*
- [x] **Phase 8 - Settings, Appearance, External GUI IPC and desktop completeness (TypeScript NXUI2 + Liquid-Glass & Ribbon-Wave native C renderer)** - partial (2026-12-25: host-compiled TypeScript UI source `ui/src/*.ts` -> Ed25519+BLAKE2b signed `NXUI2` bundle verified post-auth on-device with tamper rejection, cached layered ribbon-wave wallpapers + 2-pass blurred Liquid-Glass compositor, Calendar & System Health glass widgets, Control Center overlay, 10-category persistent System Settings with Auto/Light/Dark + 8 accents + 4 Icon styles + Search + Update badge, floating Glass Dock with tooltip, polished Login screen, live Files, Calculator, Activity Monitor, Lock Screen, and external sandboxed GUI app IPC `NXSURF1` with signed SDK app `notes` verified in QEMU; dynamic on-device embeddable JS/React runtime deferred)
  - [x] **TypeScript UI source & signed `NXUI2` bundle pipeline:** `ui/src/tokens.ts`, `ui/src/settings.ts`, `ui/src/compiler.ts` compiled on host (Node 26 native TypeScript, never shipped in OS) -> Ed25519+BLAKE2b signed `nexora-desktop.nxui` (872 bytes: 8 accents, 4 ribbon-wave wallpapers, 10 Settings categories) verified post-auth by freestanding `nexora-desktop` (`system/include/nexora_uibundle.h`, pinned TweetNaCl + BLAKE2b); tampered UI bundle rejected in QEMU
  - [x] **Full 10-category Liquid-Glass System Settings** (`$HOME/.config/nexora/settings.conf`, persists across reboot + `set reset`): frosted blurred sidebar with Search & live Update Available badge, Appearance (Auto/Light/Dark preview cards, 8 circular accent swatches, Default/Dark/Clear/Tinted Icon & Widget styles, 4 ribbon-wave wallpapers, Tint window background, High Contrast, Reduce Motion), Wi-Fi, Bluetooth, Network, Display (Brightness slider, Night Shift), Sound (Volume slider, Mute), Battery & Power (Low/Balanced/Performance), Keyboard & Mouse (Pointer Speed, Key Repeat, Natural Scrolling, Tap to Click), Privacy & Security, and General & Updates — with honest hardware-availability status when physical radios/audio/battery are absent in QEMU
  - [x] **Liquid-Glass Desktop, Widgets, Control Center & Login polish:** 28px translucent menu bar (live Wi-Fi/BT/Vol/RTC date & time), left Calendar & System Health glass widgets (`widgets on|off`), right Control Center (`cc`: Wi-Fi/BT/Focus/Theme pills + Display/Sound sliders), cached ribbon-wave wallpapers + blurred glass buffers (34–55 ms cached frames in QEMU TCG, 45–47 MiB idle RAM), floating Liquid-Glass Dock with active tooltip pill, and frosted-glass Login page (pre-auth stays minimal freestanding C outside `NXUI2`)
  - [x] **Everyday built-in apps:** live ext4 Files browser, Terminal, System Settings, Activity Monitor / About (live RAM bar), working Calculator (`calc`), and graphical Lock Screen (`lock`/`unlock`)
  - [x] **External sandboxed GUI app IPC (`NXSURF1`) + signed SDK GUI app `notes`:** `applications/notes/nexora_notes.c` (`nexora-app-notes-1.0.nxp`) runs under `nexora-app` (Landlock + seccomp), proves `/dev/fb0` (`EACCES`), `/etc/nexora/users.conf` (`EACCES`), and `socket(AF_INET)` (`EPERM`) are blocked, and writes a signed-app surface to `$HOME/.local/share/nexora-ipc/notes.surface` composited by `nexora-desktop` (`app notes`)
  - [ ] Dynamic on-device embeddable JS/React runtime (e.g., QuickJS), real physical-hardware Wi-Fi/Bluetooth/audio driver binding, and additional system apps *(deferred)*
- [ ] **Phase 7B - Full Internet, Wireless, Bluetooth & Firewall Stack** - planned
  - [ ] Real DHCPv4/v6 client, DNS resolver (DoH/DoT), routing & per-app firewall (`nftables`/netfilter while preserving default-deny)
  - [ ] Real WPA2/WPA3 Wi-Fi supplicant (SSID scan, connect, encrypted saved credentials, MAC randomization) + physical wireless firmware provenance review
  - [ ] Full Bluetooth stack (HCI pairing, trusted devices, A2DP audio, HID keyboard/mouse)
  - [ ] Full Mozilla Root CA bundle, TLS 1.3 client library, NTP/NTS time sync, VPN (WireGuard) and HTTP/SOCKS proxy support
- [x] **Phase 8B - Real `evdev` Mouse/Keyboard, Multi-Window Compositor & Anti-AI-Slop UI Gate (QEMU baseline)** - partial (2026-12-25: non-blocking `/dev/input/event*` `evdev` mouse/keyboard `poll()` loop + cursor, movable/resizable/snappable windows + Split View, anti-aliased SDF circles, 3-layer TypeScript design tokens with compile-time WCAG 2.2 AA contrast gate `wcag_aa=PASS`, and `docs/ui-design-system.md` verified in QEMU; full TrueType `.ttf` vector font rasterizer & hardware DRM/KMS page-flipping remain planned)
  - [x] Non-blocking `/dev/input/event*` (`evdev`) mouse pointer + keyboard shortcuts (`Super+Space`, `Super+,`, `Super+W`, `Esc`) via `poll()` (`system/include/nexora_input.h`) alongside serial test automation + seat group permission grant in `nexora-login`
  - [x] Movable & resizable multi-window compositor (`move`, `resize`, `snap left|right|full|normal`, `split <app>` Split View, working anti-aliased traffic lights, dirty-rect VRAM blit helper)
  - [x] Strict 3-layer TypeScript design tokens (`Primitive -> Semantic -> Component` in `ui/src/tokens.ts`) with compile-time WCAG 2.2 AA ≥ 4.5:1 contrast validation (`ui/src/compiler.ts`) and formal Anti-AI-Slop UI Quality Gate (`docs/ui-design-system.md`)
  - [ ] Pinned freestanding TrueType/OpenType (`.ttf`) vector font rasterizer + full SVG icon pack + hardware DRM/KMS page-flipping *(planned)*
- [x] **Phase 8C - Desktop HIG Shell & System Integration (QEMU baseline)** - partial (2026-12-25: clickable top Menu Bar dropdowns, right-click Context Menu, global Spotlight Search, Notification Center + DND, Quick Look file preview, Workspaces 1–4, and shared IPC Clipboard verified in QEMU)
  - [x] Clickable top Menu Bar dropdowns (`App`, `File`, `Edit`, `View`, `Window`, `Help`) with shortcuts and right-click Context Menu
  - [x] Global Spotlight Search (`Super+Space` / `spotlight <query>`), Notification Center (`notify`/`notifications`/`DND`), Quick Look (`quicklook <path>`), Workspaces 1–4, and shared IPC Clipboard (`$HOME/.local/share/nexora-ipc/clipboard.txt`)
  - [ ] Full Mission Control thumbnail overview, drag-and-drop between apps, and screen-reader accessibility hooks *(planned)*
- [ ] **Phase 9 - Applications, browser and software ecosystem (Brave target)** - partial prep (2026-12-25: isolated third-party runtime boundary `/opt/nexora-runtime/` and `/etc/nexora/permissions.conf` staged; isolated libc/C++ runtime, full Phase 7B networking/TLS, and Chromium/Brave build/provenance review remain planned)
  - [x] Isolated third-party runtime directory boundary (`/opt/nexora-runtime/`) and default-deny privacy portal config (`/etc/nexora/permissions.conf`)
  - [ ] Isolated third-party libc/C++ runtime + compositor bridge + **Brave browser** (Chromium-based) with telemetry-off defaults + signed remote HTTPS/Ed25519 update channel *(planned)*
- [x] **Phase 10 - Release hardening, A/B recovery & 1.0 gate (QEMU baseline)** - partial (2026-12-25: A/B root slots + `/EFI/NEXORA/slot.conf` boot-failure auto-rollback & recovery mode, update anti-rollback, deterministic kernel build timestamps & optional `NEXORA_RELEASE=1` KASLR implemented and verified in QEMU; physical hardware, true PE/COFF UKI & HSM tracked in Phase 14)
  - [x] **A/B root slots + boot-failure auto-rollback & recovery mode:** `nexora-install` provisions 3 GPT partitions (40 MiB FAT32 ESP + 72 MiB Slot A `NEXORA_ROOT_A` + Slot B `NEXORA_ROOT_B` initialized from enrolled Slot A) and writes `/EFI/NEXORA/slot.conf`; Stage 1 `init/nexora_init.c` tracks boot tries and auto-rolls back to Slot A on `tries >= 3` or Slot B mount failure, and supports `recovery=1` recovery mode
  - [x] **Update anti-rollback freshness protection** in `nexora-update` (rejects older/equal version replay, verified in QEMU)
  - [x] **Reproducible kernel build metadata** (`KBUILD_BUILD_TIMESTAMP`, `KBUILD_BUILD_USER=nexora`, `KBUILD_BUILD_HOST=nexora`) and optional `NEXORA_RELEASE=1` KASLR (`CONFIG_RANDOMIZE_BASE=y`)
- [x] **Phase 11 - Audio, Multimedia, USB Automount & Power Management (QEMU kernel & CLI baseline)** - partial (2026-12-25: kernel ALSA/HDA/VirtIO-Sound/USB-Audio, ACPI backlight, exFAT, and `/usr/bin/nexora-audio` verified in QEMU with `VirtIO SoundCard` -> `sound=available`, `backlight=present`; audio mixing daemon, media codecs, suspend/hibernate, webcam & printing remain planned)
  - [x] Kernel audio (`CONFIG_SOUND`, `CONFIG_SND`, `CONFIG_SND_PCM`, `CONFIG_SND_HDA_INTEL`, `CONFIG_SND_VIRTIO`, `CONFIG_SND_USB_AUDIO`), `CONFIG_BACKLIGHT_CLASS_DEVICE`, `CONFIG_EXFAT_FS`, and `/usr/bin/nexora-audio` (verified real `VirtIO SoundCard` in QEMU + safe-eject helper)
  - [ ] Audio mixing daemon (PipeWire-like per-app volume), image/audio/video decoders (PNG/JPEG/WebP/Opus/H.264), USB automount daemon, sleep/suspend (`s2idle`/S3), webcam (V4L2), and printing (IPP) *(planned)*
- [x] **Phase 12 - Real Daily-Driver Built-In Applications (QEMU baseline)** - partial (2026-12-25: Text Editor with unsaved-dot & save, Files `mkdir` + Move to Trash, PPM Screenshot capture, and kernel `CONFIG_UNIX98_PTYS` + `devpts` `/dev/pts/ptmx` verified in QEMU; full VT100 PTY Terminal UI, tabs/archives/syntax highlighting, Media/PDF Viewers & Disk Utility remain planned)
  - [x] **Files (CRUD/Trash baseline):** `mkdir`, Move to Trash (`$HOME/.Trash`), live directory browser
  - [x] **Text Editor (`APP_EDITOR`):** open/edit/save with unsaved-dot indicator in title bar
  - [x] **Screenshot (`screenshot`):** captures 1280×720 framebuffer to `$HOME/Pictures/nexora-shot.ppm` with notification
  - [x] **PTY Foundation:** `CONFIG_UNIX98_PTYS=y` + PID 1 `devpts` mount (`/dev/pts/ptmx` verified ready)
  - [ ] Full VT100/ANSI PTY Terminal emulator, Files copy/move/rename/tabs/archives, syntax-highlighted Editor, Image/Media/PDF Viewers, Disk Utility & Graphical Software Center *(planned)*
- [x] **Phase 13 - Multi-User, Encrypted Keychain, Privacy Portals & Full-Disk Encryption (QEMU baseline)** - partial (2026-12-25: `/usr/bin/nexora-vault` encrypted BLAKE2b Keychain seal/unseal + tamper/wrong-password rejection, `/etc/nexora/permissions.conf` privacy portals, and kernel `CONFIG_DM_CRYPT` + `CONFIG_CRYPTO_AES_NI_INTEL`/`XTS`/`SHA256` -> `/dev/mapper/control` `dm_crypt=ready` verified in QEMU; multi-user GUI & Stage 1 LUKS2 unlock prompt remain planned)
  - [x] **Encrypted Keychain Vault (`/usr/bin/nexora-vault`):** keyed BLAKE2b stream + MAC authenticated seal/unseal (verified valid unseal + wrong-password rejection in QEMU, zero plaintext on disk)
  - [x] **Privacy Portals Config (`/etc/nexora/permissions.conf`):** default-deny per-app network/camera/mic/file rules
  - [x] **FDE / dm-crypt Kernel Foundation:** `CONFIG_MD`, `CONFIG_BLK_DEV_DM`, `CONFIG_DM_CRYPT`, `CONFIG_CRYPTO_AES_NI_INTEL`, `CONFIG_CRYPTO_XTS`, `CONFIG_CRYPTO_SHA256` enabled (`/dev/mapper/control` verified `dm_crypt=ready` in QEMU)
  - [ ] Multi-user management GUI, admin elevation dialog, interactive portal permission prompts, and Stage 1 graphical LUKS2 unlock + optional TPM 2.0 sealing *(planned)*
- [ ] **Phase 14 - Physical Hardware Matrix, True PE/COFF UKI, Production HSM & 1.0 Release Gate** - planned
  - [ ] True multi-section PE/COFF UKI (`systemd-stub`/`ukify` or verified PE builder) + production HSM Secure Boot key custody (PK/KEK/db/dbx, MOK)
  - [ ] Removal of all development keys/credentials in `NEXORA_RELEASE=1` builds + power-loss crash-consistency tests + reproducible full-image builds
  - [ ] Physical x86_64 UEFI hardware support matrix (laptops, desktops, mini-PCs, Intel/AMD iGPU, GPU-less CPU-only, headless) + final GPL-2.0 / security audit

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | ✅ **Done / implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed EFI-stub kernel image with Secure Boot verification (OVMF + NEXORA dev PK/KEK/db), stage 1 initramfs switch-root to persistent NEXORA ext4 root filesystem, NEXORA freestanding system/service manager (PID 1) with oneshot + supervised daemon services and restart handling | ✅ **Done for implemented scope** (2026-12-23); ⬜ full UKI container, installer, FDE/LUKS2 + Argon2id deferred |
| 3 | NEXORA userland | Argon2id authentication/login, base CLI + shell, application sandbox policy foundation (Landlock + seccomp), deterministic BLAKE2b-256 `.nxp` package format + package manager, PID-1-inherited default-deny network policy | ✅ **Done for implemented scope** (2026-12-24); ⬜ FDE/LUKS2 unlock flow and installer/partitioning deferred (host lacked cryptsetup tooling) |
| 4 | Applications and updates | Application runtime and SDK, per-app sandbox profiles, signed reproducible packages, signed atomic updates with rollback, NEXORA sample application; FDE/LUKS2 + installer if tooling available | ✅ **Done for implemented scope** (2026-12-24): signed packages, app runtime/SDK, signed atomic update/rollback and sample app; ⬜ **FDE/LUKS2 + installer still deferred** (same host tooling/kernel-config constraint) |
| 5 | Desktop experience | Graphical boot splash, graphical Argon2id login, desktop shell/compositor with built-in apps, freestanding CPU software rendering at 1280x720, QEMU startup/render/idle-memory benchmarks, serial-driven interaction for automated tests | ✅ **Done for implemented scope** (2026-12-25); ⬜ physical-hardware validation, keyboard/mouse/evdev input stack, externally sandboxed GUI apps, **FDE/LUKS2 + installer + production key custody deferred** |
| 6A | Installer and first-boot sign-in | Installer in the ISO (`nexora-install`): target disk selection, GPT 40 MiB FAT32 ESP + ext4 layout, copy signed kernel EFI stub/rootfs to disk, UEFI `Boot0001` entry via efivarfs, install-time username/Argon2id password setup (replacing dev credentials), reboot from installed disk to splash → graphical login → desktop, automated QEMU install-boot-sign-in-persistence test (`tests/qemu_m6a_test.py`) | ✅ **Done / implemented and verified in QEMU** (2026-12-25); feeds the physical USB installer in 6B |
| 6B | Physical hardware enablement and real-hardware validation | USB xHCI/EHCI + HID + mass storage, SATA/AHCI, NVMe, evdev keyboard/mouse, ACPI battery/AC/button/thermal, DRM/SimpleDRM + headless fallback (`-vga none`), local `/var/log/nexora-boot.log` + `pstore` + RTC; physical-laptop matrix, FDE/LUKS2 & production Secure Boot deferred | 🟡 **Partial (QEMU controller/headless baseline verified 2026-12-25)**; ⬜ physical-laptop matrix, FDE/LUKS2 & production Secure Boot deferred |
| 7 | Connectivity: Wi-Fi, Bluetooth and networking | Ethernet (`virtio-net`/`e1000e`), virtual Wi-Fi (`cfg80211`/`mac80211`/`mac80211_hwsim` -> `wlan0`), Bluetooth core (`CONFIG_BT`), freestanding `/usr/bin/nexora-net`, Root CA anchor, RTC, airplane mode & per-app policy while preserving default-deny `EPERM`; physical wireless firmware blobs & WPA2/WPA3 supplicant deferred | 🟡 **Partial (QEMU baseline + virtual `wlan0` verified 2026-12-25)**; ⬜ physical wireless firmware & DHCP/DNS/WPA2/WPA3 supplicant deferred |
| 8 | Settings, Appearance and desktop completeness | Host-compiled TypeScript `NXUI2` signed UI bundle, cached layered ribbon-wave wallpapers + 2-pass blurred Liquid-Glass compositor, Calendar & System Health widgets, Control Center, 10-category persistent System Settings, floating Glass Dock, Files/Terminal/Activity Monitor/Calculator/Lock Screen, and external sandboxed GUI app IPC (`NXSURF1` + signed SDK `notes`); dynamic on-device JS/React runtime deferred | 🟡 **Partial (QEMU Liquid-Glass + `NXUI2` + external GUI IPC verified 2026-12-25)**; ⬜ dynamic on-device JS/React runtime deferred |
| 9 | Applications, browser and software ecosystem | Planned target browser **Brave** (Chromium-based), isolated third-party runtime/libc boundary, signed/sandboxed packaging, Phase 8 compositor IPC + Phase 7 explicit per-app network policy, telemetry-off defaults, provenance/license review, signed remote update/package channel, browser acceptance tests; additional apps after baseline | ⬜ **Planned (not started)**; no browser or third-party software is installed |
| 10 | Release hardening, UKI, A/B recovery and 1.0 gate | A/B root slots (`NEXORA_ROOT_A` + `NEXORA_ROOT_B`) + `/EFI/NEXORA/slot.conf` auto-rollback & recovery mode, `nexora-update` anti-rollback, deterministic kernel build metadata & optional `NEXORA_RELEASE=1` KASLR; full multi-section PE/COFF UKI, production HSM key custody, power-loss testing & 1.0 audit deferred | 🟡 **Partial (QEMU A/B slots + auto-rollback + anti-rollback + KASLR verified 2026-12-25)**; ⬜ full PE/COFF UKI, HSM key custody & 1.0 audit deferred |

## Feature status at a glance (Phase 5 vs planned)

| Feature / need | Phase 5 actual status | Planned phase / target |
| --- | --- | --- |
| **Settings** | Only a read-only in-process **Settings view** showing display, logical layout, renderer, theme, compositor and input; no editable settings or persistence | **Phase 8** - functional Settings hub with search, categories, persistent user/system settings and reset |
| **Appearance** | Only teal/violet theme toggle via serial `t`; no wallpaper picker, light/dark mode, accent/font/icon/panel customization or accessibility theme controls | **Phase 8** - Appearance settings (light/dark/system, accents, wallpaper, fonts, icons, cursor, panel/dock layout, animations, high contrast) |
| **UI polish / design system** | Basic functional Phase 5 compositor and views; not yet a polished design system or macOS-inspired finish | **Phase 8** - original macOS-inspired polish (top bar, dock, unified Settings, refined typography/icons/window chrome, subtle depth/motion, polished login/lock/installer flows) that runs on CPU software rendering at 1280×720+ |
| **UI stack / languages** | Phase 5 desktop is freestanding C only; no TypeScript/JavaScript UI runtime, Node.js, Electron or browser DOM | **Phase 8** - TypeScript UI source with planned React/TSX component layer, host-side TS/React build tooling, signed UI bundles on approved sandboxed embeddable JS engine, native bridge to C compositor/services, no Node/Electron/browser shell |
| **GPU-less / CPU-only graphics** | Phase 5 uses EFI framebuffer + CPU software renderer only in QEMU; no physical integrated-only/no-GPU validation, no hardware display drivers, and no headless/no-display fallback test | **Phase 6B** - integrated-graphics/CPU-only/framebuffer paths and serial/headless fallback with physical acceptance test; **Phase 8** - lightweight polished UI under CPU-only rendering |
| **Broad hardware compatibility** | QEMU/OVMF x86_64 only; no physical hardware matrix or support list; no blanket compatibility guarantee | **Phase 6B** - per-model supported x86_64 UEFI matrix (laptops/desktops/mini-PCs/VMs, integrated/CPU-only/headless); target 100% of documented tested matrix, no claim for untested hardware or unsupported platforms (32-bit x86/ARM/legacy-BIOS-only) |
| **Functional completeness** | Phase 5 is a development desktop with static in-process views and many deferred features; not every menu/setting/app works | **Phases 6A-10** - end-to-end implementation + acceptance evidence; definition of done = no dead controls/placeholders in shipped features, settings persist, absent hardware degrades gracefully |
| **Wi-Fi** | Not supported: no Wi-Fi driver/firmware, no `cfg80211`/supplicant/network stack, no UI; image boots with `-nic none` and default-deny network | **Phase 6B** drivers/firmware + **Phase 7** Wi-Fi network manager/settings (WPA2/WPA3, scan/connect, saved networks, airplane mode, no custom crypto) |
| **Bluetooth** | Not supported: no Bluetooth HCI/controller driver/firmware, no pairing stack, no UI | **Phase 6B** drivers/firmware + **Phase 7** Bluetooth pairing/trusted devices/audio/input profiles/airplane mode |
| **Root CA certs / NTP** | Not supported: no CA trust store, no NTP time sync | **Phase 7** - pinned Root CA bundle + RTC/NTP sync (required for HTTPS browsing and signed remote updates) |
| **Sound / audio** | No audio stack or audio settings (`CONFIG_SOUND`/`CONFIG_SND` unset) | **Phase 6B** drivers + **Phase 8** volume/devices/per-app audio settings |
| **Display / GPU** | Basic EFI framebuffer + CPU software renderer at 1280x720; no hardware GPU/DRM drivers, no physical integrated-only/CPU-only test, no resolution/brightness/multi-monitor controls | **Phase 6B** GPU/DRM when available + integrated-only/CPU-only/framebuffer fallback and headless fallback; **Phase 8** display settings |
| **Power / battery / thermal** | No battery/AC/thermal/power UI; minimal ACPI core only | **Phase 6B** ACPI drivers + **Phase 8** power/battery/suspend settings |
| **Keyboard / mouse / touchpad** | Desktop is driven by line-oriented serial commands; no evdev/input drivers or UI settings | **Phase 6B** input stack + **Phase 8** input settings |
| **Accounts / session** | Fixed development credentials; login/logout only; no account management UI | **Phase 6A** install-time account setup + **Phase 8** account/session management UI |
| **Everyday apps** | Built-in Welcome, Files, Terminal, Settings, About views are in-process/static; no real file manager/editor/media apps | **Phase 8** real file manager, terminal emulator, editor, archive/image/media/calculator, screenshot/recorder, system monitor, disk/storage, update/recovery UI |
| **External GUI app IPC** | Not supported: built-in views run in-process; `nexora-app` is text-mode only | **Phase 8** - compositor IPC, shared-memory buffers, clipboard mediation and file-chooser portal for externally sandboxed GUI apps |
| **Notifications / shell** | Static panel/dock/status line; no notification center, quick settings, launcher search, workspaces, window move/resize/snap or lock screen | **Phase 8** desktop shell/window management and notifications |
| **Accessibility / locale** | No accessibility features or locale/timezone/keyboard-layout settings | **Phase 8** accessibility, date/time, language/region and keyboard settings |
| **Browser** | None installed; no browser runtime, network, audio, input or GPU support | **Phase 9** - target browser **Brave** + isolated third-party runtime/libc boundary (requires Phases 6B, 7 and 8) |
| **Installer / physical hardware** | No installer; QEMU-only virtio-blk/EFI fb/serial; no real disk/USB/NVMe/SATA/GPU drivers | **Phase 6A** installer/first-boot sign-in; **Phase 6B** physical hardware, local diagnostics and reference-laptop validation |
| **UKI / A-B recovery / release hardening** | Signed EFI stub (not full UKI), single rootfs with manual rollback, dev keys/credentials, KASLR off | **Phase 10** - full PE/COFF UKI, A/B slots + auto-rollback + recovery boot, anti-rollback freshness, KASLR, reproducible builds, 1.0 audit |

## Currently installed software (Phase 5 image)

The Phase 5 ISO/rootfs is a QEMU live/test image containing only NEXORA-owned
userspace plus upstream Linux kernel/Argon2/TweetNaCl. There is **no package
manager for host distributions and no third-party browser or desktop
application** (no Brave, Chrome, Firefox, Chromium, Electron, apt, dpkg,
pacman, flatpak or snap) in the image.

**NEXORA freestanding system binaries (built by `scripts/build-system.sh`):**

- `/sbin/nexora-init` - PID 1 system/service manager
- `/sbin/nexora-login` - Argon2id login; selects `desktop` or `shell` session
- `/usr/bin/nexora-sh` - base shell/CLI
- `/usr/bin/nexora-sandbox`, `/usr/bin/nexora-probe` - Landlock + seccomp
  sandbox launcher and verification probe
- `/usr/bin/nexora-pkg` - signed `NXPKG2` package manager
- `/usr/bin/nexora-app` - per-app sandbox runtime (currently text-mode)
- `/usr/bin/nexora-update` - signed `NXUPD1` atomic update/rollback tool
- `/usr/bin/nexora-passwd` - Argon2id PHC password helper
- `/usr/bin/nexora-install` - Phase 6A freestanding interactive installer (GPT + FAT32 ESP + ext4 rootfs + Argon2id user enrollment + UEFI `Boot0001`)
- `/usr/bin/nexora-net` - Phase 7 freestanding connectivity & network policy manager (Ethernet discovery, airplane mode, per-app allowlist, Root CA/RTC status)
- `/usr/bin/nexora-desktop` - Phase 5/8 macOS-inspired double-buffered desktop shell/compositor with persistent Settings Hub, Files, Terminal, System Monitor, Calculator and Lock Screen
- `/usr/libexec/nexora-boot-report`, `/usr/libexec/nexora-splash`,
  `/usr/libexec/nexora-heartbeat`, `/usr/libexec/nexora-restart-probe` -
  boot splash and configured services (`rootfs/etc/nexora/services.conf`)

**Desktop built-in apps (compiled into `nexora-desktop`, not separate
executables or packages):** Welcome, Files, Terminal, Settings, About. They
are in-process views driven by serial commands, not externally loaded
sandboxed GUI applications. These are visual/status views in Phase 5: the
**Settings** view is read-only (shows display/layout/renderer/theme/compositor/
input) and a functional Settings hub is planned for Phase 8.

**Preloaded signed package/update artifacts (not third-party software):**

- `/var/lib/nexora/packages/nexora-hello-1.0.nxp` - demo package (installed
  on demand with `nexora-pkg install`)
- `/var/lib/nexora/packages/nexora-app-welcome-1.0.nxp` - the `welcome` SDK
  sample app package (text-mode sandbox runtime, installed on demand)
- `/var/lib/nexora/updates/nexora-update-1.1.nxu` - signed update bundle
  carrying `nexora-hello` 1.1 and `nexora-app-welcome` 1.1 (plus tampered
  negative fixtures `nexora-update-1.1-tampered.nxu` and
  `nexora-hello-1.0-tampered.nxp`)

**Not installed / not present:** Brave or any web browser, office/graphics/
media software, GitHub/Electron apps, host distribution tools/libraries, GPU
or audio stack, Wi-Fi/Ethernet network stack. The planned browser target is
**Brave** (see the browser plan below and Phase 9); it is not implemented or
verified yet.

## Languages and build tooling

Phase 5 uses the following languages/tooling. **Shipped NEXORA code is
freestanding C only**; Bash, Python and Make are host-side build/test tooling
inside WSL2 and are not part of the boot image.

| Language / format | Used for | Role in Phase 5 |
| --- | --- | --- |
| **C** (freestanding GNU C, GCC 13.3) | NEXORA stage 1 init, PID 1 manager, Argon2id login/auth, `nexora-sh`, `nexora-sandbox`/`nexora-probe`, `nexora-pkg`, `nexora-app`, `nexora-update`, `nexora-passwd`, `nexora-desktop`/`nexora-splash` and services, SDK sample app/helpers | **Shipped** — static freestanding ELF binaries built with `-ffreestanding -nostdlib -static -no-pie`; no libc/dynamic loader/undefined symbols; raw syscall wrappers |
| **Upstream C and x86_64 assembly** | Pinned Linux 6.18.70 kernel (`kernel/source.lock`, built with upstream Kbuild; includes upstream architecture assembly) | **Shipped** — single signed kernel EFI stub image; no NEXORA-owned assembly files |
| **Upstream C libraries** | Pinned Argon2/BLAKE2b (`phc-winner-argon2`) and TweetNaCl Ed25519 sources linked as upstream objects | **Shipped** — linked into NEXORA binaries; provenance/license recorded in `docs/provenance.md` |
| **GNU Bash** | Fetch/verify, build, signing, rootfs/ISO generation, QEMU helpers (`scripts/*.sh`, `tools/nexora-sdk/build-app.sh`) | **Host only** — WSL2 build tooling, not in ISO/rootfs |
| **Python 3** | Host package/update builders (`scripts/build-packages.py`, `scripts/build-updates.py`, `scripts/nxp_format.py`), SDK app builder (`tools/nexora-sdk/build_app.py`), automated tests/QEMU harness (`tests/*.py`) | **Host only** — build/test tooling; not in ISO/rootfs |
| **GNU Make** | Top-level build/test entry points (`Makefile`) | **Host only** — WSL2 build/test tooling; not in ISO/rootfs |
| **Markdown** | Repository documentation (`README.md`, `docs/`, component READMEs) | **Repository docs only** (`NEXORA.txt` is the shipped text notice) |
| **JSON, shell/config/lock formats** | Package/update manifests and test evidence (`*.json`), kernel config/fragment, lock pins, rootfs config (`*.conf`) | Manifests/config/fixtures as staged; data formats, not programming languages |
| **TypeScript / React/TSX (planned Phase 8 UI)** | Planned UI source language and planned component layer for Settings, desktop shell and built-in apps; host TypeScript/React build tooling only | **Planned only — not present in Phase 5**; requires approved sandboxed on-device JS engine, signed UI bundles, native bridge and budget validation |

**Explicit non-usage in Phase 5:** no Rust, Go, C++, or shipped
JavaScript/TypeScript/Node.js/Electron userland is present in the NEXORA image;
`nexora-sh` is a NEXORA freestanding C shell, not Bash. Host Python/Bash/Make
exist only in the development environment (WSL2) and are not runtime
dependencies of the OS. TypeScript UI is **planned for Phase 8**, not used in
Phase 5.

**Future phases:** native NEXORA system/userland code in Phases 6A/6B/7/8/10 is
expected to continue in freestanding C with upstream-kernel C/assembly and host
Bash/Python/Make tooling. **Phase 8 plans TypeScript as the UI source language**
(with React/TSX as the planned component layer): TypeScript/React are compiled
and bundled on the host in WSL2, and the signed UI bundle is executed on-device
by an approved embeddable JS engine compiled into NEXORA with Landlock+seccomp
sandboxing, memory/CPU quotas, no direct hardware/filesystem/network access by
default, no telemetry and a narrow native bridge to the C compositor/settings/
services—no Node.js, Electron, Chromium or browser DOM as the OS shell.
Brave/Chromium integration (Phase 9, not started) would introduce upstream
C++/web-technology components and an isolated third-party runtime/libc boundary
only under a future approved build/provenance/sandbox plan; no browser code or
toolchain is present now.

**Considered/future languages (not used in Phase 5):**

- **TypeScript (planned Phase 8 UI):** the chosen future UI source language for
  NEXORA settings/desktop/built-in app surfaces. It is not used in Phase 5;
  Phase 8 must pin and license-review the TypeScript compiler and the approved
  JS engine, document bundle/runtime size and memory/frame timings, and prove
  sandbox/network-denial behavior within the lightweight budgets.
- **JavaScript (generated UI runtime output):** the compiled/bundled artifact
  executed by the approved on-device JS engine; not a native OS/kernel language
  and not shipped in Phase 5.
- **React/TSX (planned Phase 8 UI component layer):** allowed only as an
  approved, pinned upstream UI library compiled to the JS engine and rendered
  through a custom native NEXORA renderer—not a browser DOM, not Electron and
  not Node.js. If React overhead exceeds the 2 GB RAM / ISO ≤2 GB / CPU-only
  frame budget, the roadmap requires documenting and choosing a lighter
  TypeScript UI layer rather than exceeding budgets.
- **Rust:** not used anywhere in the Phase 5 image or build. It is a possible
  future option for memory-safe NEXORA components only after a freestanding
  (`no_std`/no host runtime) toolchain, reproducible-build, audit, provenance
  and lightweight-budget plan is approved; it is not a current dependency.
- **C++:** not used by NEXORA-owned code in Phase 5. It may appear only as
  upstream third-party code (for example Brave/Chromium in Phase 9) after the
  approved runtime/sandbox/provenance plan; it is not part of the baseline OS
  userspace or desktop.
- **Assembly:** the pinned upstream Linux kernel already includes x86_64
  assembly; NEXORA-owned code currently has no assembly files (C only). Future
  low-level boot/CPU-specific routines may use audited assembly only when
  necessary and documented in provenance.

## Browser plan: Brave (target, not implemented)

**Target/default browser for NEXORA OS: Brave.** It is **not installed,
packaged or verified in Phase 5**; the current image has no browser at all.
Brave is Chromium-based third-party software and cannot simply be copied from
a host distribution into NEXORA: the OS currently has a freestanding userspace
with no libc/dynamic loader, no network stack, no audio stack, no
keyboard/mouse/evdev input and no GPU/DRM driver. Integration is planned in
**Phase 9** (after Phase 6B hardware, Phase 7 networking/Root CA/NTP, and
Phase 8 compositor IPC/window management) and requires:

- an approved runtime/porting architecture and sandbox profile (Landlock +
  seccomp) consistent with NEXORA's independent-image and no-host-distro
  rules;
- signed packaging/updates, pinned source/version provenance, and complete
  license/notice review for Brave, Chromium and bundled third-party components
  (including MPL-2.0 and Chromium third-party licenses);
- explicit per-app network permission while keeping the system default-deny
  policy, plus telemetry/background-service defaults reviewed and documented;
- input, audio and rendering prerequisites (Phase 6B physical keyboard/
  touchpad, framebuffer/GPU path) and validation against the 2 GB RAM /
  ISO-size / 1280x720 budgets;
- browser acceptance tests in QEMU first, then physical hardware; until then
  no browser compatibility or performance is claimed.

## Phase 6A deliverables (M6A, verified 2026-12-25)

- `kernel/config/nexora-x86_64.fragment`, `kernel/config/nexora-x86_64.config`, `scripts/build-kernel.sh` - enabled and verified `CONFIG_EFI_PARTITION=y`, `CONFIG_VFAT_FS=y`, `CONFIG_ISO9660_FS=y`, `CONFIG_BLK_DEV_LOOP=y`, `CONFIG_SATA_AHCI=y`, `CONFIG_BLK_DEV_SR=y` (bzImage 3.9 MB).
- `init/nexora_init.c`, `scripts/build-init.sh` - updated stage 1 initramfs root discovery to support installed GPT root partitions (`/dev/vda2`, `/dev/sda2`), raw unpartitioned ext4 root images (`/dev/vda`, M2-M5 compatibility), and live ISO boot (`/dev/sr0` -> `/iso/nexora/rootfs.ext4` copied to tmpfs and mounted via `/dev/loop0`, moving `/iso` to `/media/iso`).
- `system/installer/nexora_install.c` (`/usr/bin/nexora-install`, 31,936 bytes freestanding ELF64, no libc) - lists candidate block devices, prompts for target disk/username/no-echo password/YES confirmation, writes Protective MBR + Primary/Backup GPT with IEEE CRC32 and random GUIDs, formats 40 MiB FAT32 ESP, mounts `vfat` and installs signed `EFI/BOOT/BOOTX64.EFI`, writes ext4 rootfs to partition 2, enrolls the new Argon2id account (fresh random salt, replacing fixed development credentials), creates `/home/<user>` (`1000:1000`), and creates UEFI `Boot0001` + `BootOrder` via `/run/nexora/efivars`.
- `system/auth/nexora_login.c`, `scripts/build-iso.sh`, `scripts/build-rootfs.sh`, `scripts/build-system.sh`, `Makefile` - ISO carries `/nexora/BOOTX64.EFI` and `/nexora/rootfs.ext4` (101 MB total); root login on the live ISO launches `session=installer-shell`; `make test-m6a` added and wired into `make test`.
- `tests/qemu_m6a_test.py` (`make test-m6a`) - PASS in 41.6s (QEMU TCG, 2 vCPU, 2048 MB, Secure Boot OVMF): Boot 1 live ISO install to blank 256 MiB disk -> Boot 2 detached ISO boot from installed `/dev/vda2` (`boot-count=1`, old dev credentials rejected, wrong password rejected, `alice` graphical desktop) -> Boot 3 reboot persistence (`boot-count=2`, `alice` graphical desktop); full regression `make test && make debug` PASS (3m19s).

## Phase 5 deliverables (M5, verified 2026-12-25)

- `system/include/nexora_font5x7.h` - original NEXORA 5x7 ASCII glyph table
  written for this project (no third-party font data) and
  `system/include/nexora_gfx.h` - freestanding software renderer using
  `/dev/fb0` fbdev ioctls + `mmap` (no libc, no GPU/DRM dependency). Draws a
  1280x720 logical canvas centered in the current framebuffer mode for 16/24/32
  bpp: gradients, rounded-rect fills/outlines, circles, rings, lines and text.
- `system/desktop/nexora_splash.c` (`/usr/libexec/nexora-splash`) - oneshot
  graphical boot splash service: branded card, rings, wordmark and progress
  bar rendered to the framebuffer, holds 2500 ms, logs
  `NEXORA-SPLASH: rendered width=... height=... bpp=... logical=1280x720
  render_ms=... hold_ms=2500`.
- `system/auth/nexora_login.c` (graphical mode) - selects the session from
  root-owned `/etc/nexora/session.conf` (`desktop` default, or `shell`), renders
  the Argon2id login screen on `/dev/fb0` (`credentials`, `password`,
  `verifying`, `error`, `granted`; `NEXORA-GUI: screen stage=...`), keeps the
  existing line-oriented serial prompts and no-echo password handling, and
  after authentication drops to uid/gid 1000 and execs `/usr/bin/nexora-desktop`
  passing the already-open framebuffer as fd 3 (the unprivileged desktop never
  opens `/dev/fb0`). Falls back to the text session if the framebuffer cannot
  be opened.
- `system/desktop/nexora_desktop.c` (`/usr/bin/nexora-desktop`) - desktop shell
  and software compositor running as uid 1000: top panel, dock, status line,
  composited windows for built-in apps **Welcome**, **Files**, **Terminal**,
  **Settings** and **About**; teal/violet themes; logs
  `NEXORA-DESKTOP: compositor ready ... uid=1000 render_ms=...`,
  `NEXORA-DESKTOP: draw frame=... app=... theme=... render_ms=...`, idle memory
  from `/proc/meminfo` and `NEXORA-DESKTOP: exit frames=...`. Interaction in
  this milestone is line-oriented over the serial console
  (`1..5`/app names, `0`/`close`, `t`/`theme`, `q`/`quit`); the built-in apps
  render in-process and are not externally loaded sandboxed applications.
- `system/manager/nexora_init.c`, `rootfs/etc/nexora/services.conf` - service
  order `boot-report` oneshot, `splash` oneshot, then `heartbeat`,
  `restart-probe`, `login` daemons; PID 1 closes the framebuffer console after
  oneshots so runtime service logs/readiness go to serial only and never
  overwrite the graphical login or desktop.
- `kernel/config/nexora-x86_64.fragment`/`.config`, `scripts/build-kernel.sh` -
  enable and require `CONFIG_FB_DEVICE=y` so `/dev/fb0` exists alongside
  `CONFIG_FB_EFI=y`/`CONFIG_SYSFB=y`.
- `scripts/build-system.sh`, `scripts/build-rootfs.sh` - build/audit
  `nexora-splash` and `nexora-desktop`; default `build/nexora-rootfs.ext4`
  boots the `desktop` session while
  `build/nexora-rootfs-shell.ext4` carries `session.conf=shell` for the
  text-mode M3/M4/GDB regression tests.
- `tests/qemu_m5_test.py` (`make test-m5`, also in `make test`) - Secure Boot
  QEMU test with VGA EDID 1280x720: verifies splash, graphical login stages,
  wrong-password rejection without echo, correct uid 1000 desktop login, each
  desktop app view, window close, theme switch, unknown command, quit and
  login service restart; captures PNG screenshots, checks pixel stats,
  distinct frames, deterministic login screen, idle RAM, render timings and ISO
  size; writes `m5-*.png`, `m5-desktop-serial.log`, `m5-desktop-test.json`,
  `m5-qemu.log`.
- Documentation updated with Phase 5 facts, security model, provenance and
  explicit deferrals.

### Verified Phase 5 results (TCG, 2026-12-25)

- `tests/qemu_m5_test.py`: PASS in 16.36 s (QEMU TCG, 2 vCPU, 2048 MB, Secure
  Boot OVMF, VGA EDID 1280x720; signed ISO 101,042,176 bytes, desktop rootfs
  64 MB):
  - splash rendered in 30 ms and held 2500 ms; desktop ready at 11.17 s after
    boot start;
  - 18 render timings recorded, max 77 ms per frame (budget 1000 ms);
  - idle memory from `/proc/meminfo` at desktop ready: used 49,760 kB
    (~48.6 MiB) of 2,009,152 kB total (budget 512 MB);
  - all 11 screenshots 1280x720, 921,600 non-black pixels, 68-84 sampled
    colours; login and re-login frames pixel-identical; teal/violet accent
    pixels verified; passwords absent from serial transcript and evidence.
- `make test` regression: package and update host tests PASS, M2 boot PASS
  33.6 s, M3 userland PASS 11.5 s, M4 update/app PASS 10.4 s, M5 desktop PASS
  16.3 s; `make debug` PASS (GDB breakpoints) on the shell-session rootfs
  variant.
- These results are QEMU/OVMF TCG only; no physical-hardware validation was
  performed.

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

## Current hardware compatibility (as of Phase 5)

**No 100% laptop compatibility claim.** NEXORA OS is verified only under
QEMU/OVMF with emulated devices; it is not yet laptop-ready and several
peripheral classes have no driver at all.

| Hardware / port | Phase 5 status | Driver / config notes |
| --- | --- | --- |
| Boot / Secure Boot | Verified under QEMU/OVMF only | Signed kernel EFI stub with development keys; physical laptop firmware needs production key custody/MOK/db enrollment |
| Root storage | Virtio-blk only (`/dev/vda`) | `CONFIG_VIRTIO_BLK=y`; `CONFIG_ATA`, `CONFIG_SATA_AHCI`, `CONFIG_BLK_DEV_NVME`, `CONFIG_SCSI`, `CONFIG_MMC` not enabled |
| USB ports / USB boot | Not supported | `CONFIG_USB_SUPPORT` unset; no xHCI/EHCI/UHCI, USB HID or USB mass storage; USB ports will not work |
| Internal keyboard/touchpad | Not supported | `CONFIG_INPUT_EVDEV`, keyboard, mouse, touchpad and `CONFIG_HID_SUPPORT` unset; desktop is driven over serial |
| Display | Basic EFI framebuffer only | `CONFIG_FB_EFI=y`, fbdev software renderer; `CONFIG_DRM` unset (no Intel/AMD/NVIDIA GPU, backlight or rotation drivers) |
| ACPI / power | Minimal ACPI core only | Battery, AC, power button, thermal and watchdog support unset |
| Audio | Not supported | `CONFIG_SOUND`/`CONFIG_SND` unset |
| Wi-Fi / Bluetooth / Ethernet | Disabled by design | `CONFIG_NETDEVICES` unset and no WLAN/NIC drivers; default-deny network policy |
| Kernel modules | Not supported | `CONFIG_MODULES` unset; current image is a single built-in kernel, so adding drivers means enabling built-ins or designing a module policy |
| Installer / real disk | Not implemented | 64 MB ext4 image embedded in ISO and attached as virtio-blk; no partitioning or USB install flow |

To make NEXORA OS usable on physical laptops and actually test the **install →
reboot → sign in → desktop** flow on real hardware, the work is split into:

- **Phase 6A (QEMU acceptance first):** installer program in the ISO, disk
  partitioning/format, install signed kernel + rootfs to disk, UEFI boot entry,
  install-time username/Argon2id password setup, and an automated QEMU test
  that installs to a blank disk, boots from it without the ISO, signs in, and
  persists across reboot. This delivers a testable installed-OS flow before
  physical drivers are complete.
- **Phase 6B (physical hardware):** USB/SATA/NVMe/input/ACPI/GPU drivers,
  module/firmware policy, Secure Boot production enrollment, FDE/LUKS2, a
  physical USB installer image, and a named reference-laptop acceptance gate
  (UEFI boot, install to internal disk, reboot, real keyboard/touchpad sign-in,
  desktop, USB port/storage checks). Specific laptop models are validated one
  by one and recorded in a support matrix; a blanket “100% compatible with
  every laptop brand and USB port” guarantee is not possible without physical
  hardware testing.

## Deferred beyond Phase 5

- **Installer and first-boot sign-in** — planned as **Phase 6A** above and
  still not implemented: there is no install-to-disk program, partitioning,
  UEFI boot-entry creation or install-time account enrollment yet. The current
  ISO is a QEMU live/test image with a 64 MB ext4 rootfs and fixed development
  credentials, not an installed OS.
- **Physical-hardware drivers and laptop compatibility** — planned as
  **Phase 6B** above: USB (xHCI/EHCI/UHCI, HID, mass storage), SATA/AHCI, NVMe,
  MMC, PCIe MSI/ECAM, evdev keyboard/touchpad, ACPI battery/AC/power/thermal,
  GPU/DRM/backlight, audio, Wi-Fi/Bluetooth, kernel module strategy and
  physical-hardware validation. Current Phase 5 runtime is QEMU/OVMF only,
  USB ports do not work and no 100% compatibility with all laptop brands/ports
  is claimed. The physical-hardware acceptance target is to test the installed
  NEXORA OS on real hardware: UEFI boot → USB installer → install to internal
  disk → reboot → splash → graphical sign-in → desktop; this requires Phase 6A
  plus Phase 6B.
- **Full-disk encryption (dm-crypt/LUKS2 + Argon2id)** and its unlock flow
  (still not implemented: verification host has no `cryptsetup` and apt access
  is blocked; kernel config does not yet enable dm-crypt/LUKS2; root
  filesystem remains unencrypted ext4).
- **Production update/signing key custody**: development Secure Boot and
  Ed25519 update keys only; no HSM/offline signing, key rotation/revocation,
  dbx lifecycle, MOK/Microsoft CA path or production delivery channels.
- **Physical-hardware validation, laptop drivers, keyboard/mouse/evdev or
  DRM/KMS input stack, and GPU acceleration**: Phase 5 desktop is a 1280x720
  CPU software renderer driven by the serial console under QEMU/OVMF only. No
  USB, SATA/AHCI, NVMe, MMC, GPU/DRM, ACPI battery/power/thermal, audio, Wi-Fi
  or keyboard/touchpad drivers are enabled; USB ports do not work in this
  phase and 100% compatibility across laptop brands is not claimed. See
  “Current hardware compatibility” and planned Phase 6A/6B above. Boot splash
  adds a deliberate 2.5 s hold before login.
- **Externally loaded GUI applications under `nexora-app` sandbox profiles**:
  desktop built-in apps run in-process in the compositor; the signed SDK app
  runtime remains text-mode in this phase. No desktop IPC broker, resource
  limits or GUI toolkit exists yet.
- **Brave browser and third-party software** — planned as **Phase 9** above:
  no browser or third-party desktop application is installed in Phase 5. Brave
  is the target browser but is not yet integrated, sandboxed, packaged or
  tested; it requires an isolated third-party runtime/libc boundary, Phase 6B
  input/audio/rendering, Phase 7 networking/Root CA/NTP, Phase 8 compositor
  IPC/window management, signed packaging/updates, provenance/license review
  and resource-budget validation.
- **Settings, Appearance and everyday desktop features** — planned as
  **Phase 8** above: no functional Settings hub, Appearance/theme editor,
  wallpaper/font/icon/panel customization, window management/workspaces,
  external GUI app IPC/sandbox broker, notification center/quick settings,
  accessibility options, locale/timezone UI, account management UI,
  sound/battery/display settings, or real everyday apps (file manager, editor,
  archive/image/media tools, system monitor, software center) exist yet. The
  Phase 5 Settings view is read-only and only the teal/violet theme toggle
  exists.
- **Wi-Fi, Bluetooth and networking** — planned as **Phase 7** above:
  no Wi-Fi or Bluetooth drivers/firmware, HCI/wireless stack, network
  manager/DHCP/DNS/WPA2/WPA3 supplicant, Root CA trust store, NTP time sync,
  firewall/per-app network permission UI, Ethernet configuration,
  Wi-Fi/Bluetooth settings or airplane mode exist yet. Phase 5 has no network
  stack exposed and boots with `-nic none`; implementing connectivity must
  preserve default-deny networking, explicit user-initiated connections, no
  telemetry, no custom crypto and firmware/license provenance review.
- **Production account management and installer-enrolled credentials**;
  development credentials are public test fixtures.
- **Polished macOS-inspired original UI, TypeScript UI stack, end-to-end
  functional completeness and broad hardware compatibility** — planned across
  Phases 6B/8 and tracked in "Product goals and acceptance bar" above: Phase 5
  has only basic in-process C views, teal/violet toggle, QEMU-only CPU
  rendering, no TypeScript/JS UI runtime and no physical integrated-graphics/
  no-GPU validation; dead-control-free completeness, polished design system,
  absent-hardware graceful degradation and the documented x86_64 UEFI support
  matrix must be implemented and proven before any full-product claim.
- **Release hardening, full UKI, A/B recovery and reproducibility** — planned
  as **Phase 10** above: full structured PE/COFF unified kernel image (UKI)
  with production key custody/dbx, A/B system slots, boot-failure auto
  rollback, recovery boot mode, update anti-rollback freshness, KASLR
  re-enablement, power-loss crash-consistency testing and bit-for-bit
  reproducible full-image builds.
- Broader application sandbox broker/IPC mediation/resource limits and
  additional NEXORA applications beyond the built-in desktop apps and SDK
  sample `welcome`.

## Permanent non-goals vs. deferred capabilities

**Permanent non-goals (never in scope):**

- Running `.exe` or macOS applications (not promised; inspiration only, no
  Windows/Apple code)
- Using an existing distribution as the OS base (prohibited; WSL2 Ubuntu is
  build tooling only)
- Telemetry or background data collection
- Custom cryptography

**Deferred until later phases (absent in Phase 5):**

- Network-enabled services (DHCP/DNS/WPA2/WPA3, NTP, explicit per-app
  networking and signed remote updates — planned in Phases 7 and 9 under
  default-deny policy)
- Third-party runtime/libc boundary and web browser (Brave — planned in
  Phase 9)

## Budgets to validate across phases

| Budget | Target | Status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | Phase 5: 101,042,176 bytes (~101 MB / 96 MiB, includes 64 MB ext4 root image) |
| Idle RAM (full OS) | <= 512 MB | Phase 5 desktop under QEMU/OVMF TCG at 1280x720: 49,760 kB (~48.6 MiB) used of 2,009,152 kB total via `/proc/meminfo` at desktop ready |
| Minimum RAM | 512 MB low-end floor (1 vCPU, pure CPU rendering, auto Fast Lite Mode); 2 GB recommended (4 GB daily driver) | Verified on 512 MB / 1 vCPU / no-GPU (`make test-lowend`, idle RAM ≤ 96 MiB) and 2 GB / 2 vCPU (`make test`, idle RAM ~50 MiB) |
| Storage | 16 GB min (32 GB recommended) | Root image is 64 MB; installer/partition layout deferred |
| Display | 1280x720 software rendering | Phase 5: verified 1280x720 splash/login/desktop frames in QEMU via freestanding CPU software renderer (max observed frame render 77 ms under TCG) |
| Connectivity (planned Wi-Fi/Bluetooth, Phase 7) | Must fit 2 GB RAM / ISO <= 2 GB with explicit firmware/driver footprint review | Not measured: no Wi-Fi/Bluetooth drivers, firmware or UI in Phase 5; required Phase 7 validation |
| Settings/Appearance and everyday apps (planned Phase 8) | Must fit 2 GB RAM / 1280x720 target and <= 2 GB ISO | Not measured: Phase 5 has only read-only Settings/static views and teal/violet toggle; required Phase 8 validation |
| Browser (planned Brave, Phase 9) | Must fit lightweight budgets and 2 GB RAM / 1280x720 target (or documented optional package split) | Not measured: no browser installed in Phase 5; required Phase 9 validation before any claim |
| GPU requirement | None for desktop: integrated CPU graphics (Intel/AMD iGPU) and pure CPU software rendering at 1280x720+ are required paths; discrete GPU acceleration optional; no-display systems fall back to serial/headless | Phase 5 uses EFI framebuffer + CPU software renderer in QEMU only; physical integrated-only/no-GPU and no-display headless validation required in Phase 6B |
| UI polish and responsiveness (planned Phase 8) | Original macOS-inspired polish; no dead controls; target ≤33 ms/frame (30 fps) for standard 1280x720 UI interactions with reduced-motion/low-end mode on CPU-only rendering | Phase 5 baseline in QEMU TCG: max observed frame render 77 ms; Phase 8 must optimize and measure on reference dual-core/2 GB RAM and physical integrated/CPU-only systems |
| TypeScript UI stack (planned Phase 8) | TypeScript UI source with planned React/TSX component layer; approved embeddable JS engine, signed UI bundles, sandboxed with no network/telemetry by default; must fit 2 GB RAM, ISO ≤2 GB and 1280×720 CPU-only rendering | Not present/measured in Phase 5; Phase 8 must pin compiler/TS/React/engine provenance, measure engine+bundle size and runtime/frame overhead, prove sandbox isolation and fall back to a lighter TypeScript UI layer if React exceeds budgets |
| Hardware compatibility | Target 100% compatibility across the documented, tested x86_64 UEFI support matrix (laptops, desktops, mini-PCs, VMs; integrated-only, discrete-GPU, CPU-rendered and no-display headless fallback) | Not verified: QEMU/OVMF only in Phase 5; per-model matrix in Phase 6B; no claim for untested hardware or 32-bit x86/ARM/legacy-BIOS-only platforms |
| Functional completeness | 100% of shipped features work end-to-end and persist; no placeholders/dead controls; explicit errors and recovery | Not met in Phase 5: several views/settings are read-only or deferred and many subsystems are absent; tracked across Phases 6A-10 |
| Security completeness | 100% of hard security requirements enforced and tested by default (signed boot/UKI, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates with anti-rollback, default-deny network, no telemetry, no custom crypto) | Phase 5 implements signed EFI-stub boot/Secure Boot dev workflow + integrity lockdown, graphical Argon2id login with uid 1000 handoff and root-only framebuffer access, Landlock/seccomp sandbox with per-app profiles, Ed25519-signed NXPKG2 packages + signed NXUPD1 atomic updates, and inherited seccomp default-deny network; **FDE/LUKS2, installer, production key custody, GUI app sandbox broker, full UKI, A/B slots, anti-rollback freshness and KASLR remain deferred (Phases 6A/6B/7/8/10)**; tracked in `docs/security.md` |

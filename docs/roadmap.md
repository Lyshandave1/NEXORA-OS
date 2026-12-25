# NEXORA OS roadmap

This roadmap is indicative. Phases 1-5 are the milestones implemented in this
repository; Phase 1 is fully complete, while Phases 2-5 are complete for their
implemented scope with explicitly deferred sub-items listed below. Physical
hardware validation, FDE/LUKS2, the installer, production key custody,
Settings/Appearance, Wi-Fi/Bluetooth and the planned Brave browser/third-party
software integration remain deferred.

The long-term quality bar for the finished OS—fully working features, security
by default, lightweight performance, broad hardware compatibility including
GPU-less/CPU-rendered systems, and a polished macOS-inspired original UI—is
defined in "Product goals and acceptance bar" below. These are roadmap targets,
not claims about the current Phase 5 image.

Planned phases and cross-phase quality bar after Phase 5:

- **Cross-phase quality bar** - 100% working/secured/optimized shipped
  features, CPU-only software-rendering compatibility, broad x86_64 UEFI
  hardware coverage and original macOS-inspired UI polish
- **Phase 6A** - installer and first-boot sign-in (QEMU acceptance first)
- **Phase 6B** - physical hardware enablement, real-laptop install/sign-in flow,
  GPU-less/integrated-graphics support and per-model validation
- **Phase 7** - applications, browser and software ecosystem (target browser:
  **Brave**)
- **Phase 8** - Settings hub, Appearance, macOS-inspired UI polish, TypeScript-based
  UI stack, desktop completeness and everyday built-in apps
- **Phase 9** - connectivity: Wi-Fi, Bluetooth, Ethernet/network settings and
  secure network policy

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
  - [ ] Functional Settings/Appearance, Wi-Fi, Bluetooth and everyday system apps *(deferred to Phase 8/9)*
  - [ ] Externally sandboxed GUI apps and third-party software *(deferred to later phases; browser target Brave in Phase 7)*
- [ ] **Phase 6A - Installer and first-boot sign-in (QEMU acceptance first)** - planned (not started)
  - [ ] Installer program/app carried by the NEXORA ISO: select target disk, confirm, create GPT partition layout (EFI system partition + ext4 root partition) and format
  - [ ] Install signed kernel EFI stub (`EFI/BOOT/BOOTX64.EFI`) to the ESP, write the NEXORA root filesystem to the root partition, and create the UEFI boot entry
  - [ ] Installer-time account setup: prompt for username and password, generate the Argon2id record for the new account (replace fixed development credentials)
  - [ ] Reboot from the installed disk into splash → graphical login → desktop; verify data/login persistence across a second boot
  - [ ] Automated QEMU acceptance test: boot ISO, install to a blank virtual disk, detach/remove ISO, boot from installed disk, reject wrong password, sign in, reach desktop, reboot again
  - [ ] Update initramfs/root discovery as needed for an installed partition layout; keep the existing live ISO/QEMU flows working
- [ ] **Phase 6B - Physical hardware enablement and real-hardware validation** - planned (not started)
  - [ ] USB stack: xHCI/EHCI/UHCI controllers, USB HID keyboard/mouse, USB mass storage, USB boot path
  - [ ] Storage drivers: SATA/AHCI, NVMe, MMC/SD; PCIe ECAM/MSI and device discovery for physical laptops
  - [ ] Input stack: `evdev`, keyboard, touchpad/mouse, HID; desktop keyboard/mouse interaction (no longer serial-only)
  - [ ] ACPI power/platform: battery, AC adapter, power button, thermal, lid/suspend policy
  - [ ] Display and CPU-only graphics: GPU/DRM drivers where available, backlight, rotation/panel quirks; integrated-only graphics (Intel/AMD iGPU), EFI/VGA framebuffer fallback and pure CPU software rendering with no GPU requirement; 1280x720+ desktop on real panels; detect a machine with no display adapter and fall back to serial/headless mode
  - [ ] Driver packaging policy: built-in vs loadable modules, optional audio and Wi-Fi/Bluetooth with firmware provenance/licensing review
  - [ ] Secure Boot production key custody/enrollment (MOK/db or explicit test-key enrollment path) and FDE/LUKS2 + Argon2id for real disks
  - [ ] Physical USB installer image built from the Phase 6A installer and tested on real hardware
  - [ ] **Physical-hardware acceptance gate on a named reference laptop:** boot USB installer under UEFI, install to internal disk, reboot from internal disk, reach splash → graphical login → desktop, sign in with a real keyboard/touchpad, test USB ports/storage, and record model/firmware/known issues
  - [ ] **GPU-less / CPU-only graphics acceptance gate:** boot, login and use the desktop on a physical system with integrated CPU graphics only and with software rendering only (no GPU acceleration); verify serial/headless fallback when no display adapter exists; record frame times and RAM usage against the lightweight budgets
  - [ ] Per-model physical laptop/desktop/mini-PC test matrix (QEMU controller tests plus real hardware runs); explicit supported-model list, known-issue notes and public hardware compatibility matrix
  - [ ] **Compatibility goal (honest scope):** target 100% compatibility across the documented, tested x86_64 UEFI support matrix—including integrated-graphics-only, discrete-GPU, CPU-software-rendered and no-display headless systems; validate hardware model by model and do not claim 100% for untested machines or unsupported platforms (32-bit x86, ARM, legacy-BIOS-only)
- [ ] **Phase 7 - Applications, browser and software ecosystem** - planned (not started)
  - [ ] **Target browser: Brave** (not installed or verified yet) - define and approve the integration architecture for a Chromium-based browser on NEXORA; the current image has no libc/dynamic loader, network stack, audio, keyboard/mouse input or GPU driver, and host distro binaries/libraries are not allowed in NEXORA images
  - [ ] Package Brave as a signed NEXORA application/update with a dedicated Landlock + seccomp sandbox profile and explicit provenance/license notices (Brave/Chromium and bundled third-party components); verify reproducible build/source pinning and update-signing path
  - [ ] Enable required platform support before a browser can work: keyboard/mouse/touchpad input, audio output, software rendering or GPU/DRM acceleration, display scaling, and an explicit per-app network allow policy that preserves the default-deny network baseline
  - [ ] Harden browser defaults: no telemetry by default, no background network services, crash/process isolation within the NEXORA sandbox, and documented data/cache storage under the user home
  - [ ] Validate browser resource use against lightweight budgets (RAM, ISO/rootfs size, startup, and 1280x720 rendering on 2 GB RAM) and document any required budget revision
  - [ ] Browser acceptance tests: launch from the desktop, render a page to the framebuffer, exercise HTTPS browsing/downloads, reject a tampered Brave package/update, and verify the sandbox blocks unauthorized files/network; run in QEMU first, then on physical laptop hardware after Phase 6B
  - [ ] Additional third-party or NEXORA applications after the browser baseline; each needs signed packaging, sandbox profile, provenance review and update path
- [ ] **Phase 8 - Settings, Appearance and desktop completeness** - planned (not started)
  - [ ] **Functional Settings app/hub** replacing the Phase 5 read-only Settings view: searchable categories, persistent user/system settings, permission-aware writes, keyboard/mouse navigation and reset-to-defaults
  - [ ] **Appearance settings:** light/dark/system mode; accent colors; teal/violet/custom themes; wallpaper picker and lock/login screen styling; font family/text size; icon and cursor themes; panel/dock position, size, auto-hide and layout; window decorations, corner radius, transparency and animation toggles; high-contrast mode; live preview and per-user persistence
  - [ ] **macOS-inspired original UI/UX polish and design system:** refined NEXORA design language inspired by macOS principles—clear top bar, dock/launcher, unified Settings, consistent spacing/typography/iconography, rounded window chrome, subtle depth and motion, polished login/lock/installer/update flows; original NEXORA icons/art/fonts only (no Apple code, fonts, icons, wallpapers, sounds, trademarks or macOS apps); must render well with the CPU software renderer, scale from 1280×720 upward and provide a reduced-motion/low-end mode
  - [ ] **TypeScript UI stack (planned Phase 8):** TypeScript as the UI source language for Settings, desktop shell and built-in apps, with React/TSX as the planned component layer rendered through a custom native NEXORA renderer (no browser DOM); compile/bundle on the host in WSL2 with pinned TypeScript/React tooling (never shipped as a runtime); ship signed UI bundles executed by an approved upstream embeddable JS engine compiled freestanding/static into NEXORA—no Node.js, Electron, Chromium or browser DOM required; sandbox the runtime with Landlock + seccomp, memory/CPU quotas, no direct framebuffer/device/filesystem bypass, no network or telemetry by default; expose a narrow native bridge from TypeScript UI to the C compositor/input/settings/services; keep pre-auth boot/splash/login password entry in minimal freestanding C outside the JS runtime so the JS UI starts only after authentication in the unprivileged session; reject tampered UI bundles/updates and keep the UI within the 2 GB RAM / ISO ≤2 GB / CPU-software-rendering budgets (document fallback to a lighter TypeScript UI layer if React overhead exceeds budget)
  - [ ] **Desktop shell and window management:** launcher/app search, quick-settings/status area, notification center with Do Not Disturb, clipboard history, workspaces/virtual desktops, window move/resize/minimize/maximize/snap/tile, Alt-Tab app switcher, lock screen/screensaver, and graphical logout/restart/shutdown
  - [ ] **Accounts and session:** user/account management UI (Argon2id password change, lock/switch/logout, first-boot enrolled account integration), session options and secure auto-login toggle (default off)
  - [ ] **Input and devices:** keyboard layout/repeat rate/shortcuts; mouse speed/acceleration/scroll; touchpad tap/scroll/gestures; touchscreen and tablet settings; device list with safe eject for removable storage (hardware enablement from Phase 6B)
  - [ ] **Sound and notifications:** volume/mute, output and input device selection, per-app volume, event sounds, notification preferences and Do Not Disturb (requires Phase 6B audio support)
  - [ ] **Date, time, language and region:** timezone/manual time/NTP, 12/24-hour format, locale, date/number formats, keyboard layouts and input methods (offline defaults; no telemetry)
  - [ ] **Display and power:** resolution/scale/rotation/refresh rate, multi-monitor arrangement, brightness/night light, battery status, power modes, lid/power-button/suspend policy (requires Phase 6B GPU/power drivers)
  - [ ] **Accessibility:** screen reader, magnifier, high contrast, large text, cursor size, sticky keys, keyboard navigation, reduced motion and color filters
  - [ ] **Everyday system apps:** real file manager over ext4, terminal emulator launching `nexora-sh`, text editor, archive manager, image viewer, media player, calculator, screenshot/screen recorder, system monitor, storage/disk manager, software/update center (signed `nexora-update` apply/rollback UI), backup/restore and factory-reset/recovery UI
  - [ ] **Privacy and security dashboard:** per-app permissions, network permissions/firewall status, sandbox state, telemetry-off status, Secure Boot/FDE/lock state and update status; explicit per-app consent with no background telemetry
  - [ ] **Functional completeness and graceful degradation:** every Settings item, toggle, menu, desktop action and built-in app must work end-to-end and persist across reboot; no dead controls or placeholder labels in shipped features; absent hardware (no GPU acceleration, audio, Wi-Fi/Bluetooth, battery, touchpad, etc.) shows clear disabled/unavailable states instead of failing or hanging
  - [ ] **Phase 8 acceptance tests:** Settings search/persistence/category navigation and every control end-to-end, Appearance live switch + pixel evidence, UI design/polish review with screenshot evidence and dead-control audit, TypeScript UI bundle signature/tamper rejection, JS-runtime sandbox isolation and network/telemetry-denied checks, UI runtime memory/frame budgets under CPU-only rendering, window management/notifications/workspaces, accounts/password change, accessibility, each everyday app, update/rollback/recovery UI, CPU-only/software-rendering performance at 1280×720 (frame timing, idle RAM, reduced-motion mode) and graceful degradation with hardware modules absent; run in QEMU first and on physical hardware after Phase 6B
- [ ] **Phase 9 - Connectivity: Wi-Fi, Bluetooth and networking** - planned (not started)
  - [ ] **Driver and firmware foundation:** upstream Wi-Fi (`cfg80211`/`mac80211` plus vendor drivers/firmware), Bluetooth (HCI over USB/UART plus firmware) and Ethernet NIC support; license, provenance and redistribution review recorded in `docs/provenance.md` before any firmware/driver blob is added; no host-distro drivers/firmware copied into NEXORA images
  - [ ] **NEXORA network stack and network manager service:** DHCP client, DNS resolver, WPA2/WPA3 supplicant (upstream audited implementation; no custom crypto), interface/route management and explicit user-initiated connections; preserve default-deny networking, per-app network permissions/firewall, no telemetry and no background network without explicit policy
  - [ ] **Wi-Fi settings:** scan/list networks with signal and security type, connect/disconnect, WPA2/WPA3-Personal (and Enterprise if implemented), saved networks, auto-connect toggle, hidden SSID, MAC address randomization, metered-connection flag, airplane mode, captive-portal flow and clear error messages; credentials stored in restricted storage and never logged in plaintext
  - [ ] **Bluetooth settings:** Bluetooth on/off and airplane mode, discovery/pairing with confirmation, trusted-device management, audio profiles (A2DP/HFP), input devices (keyboard/mouse/gamepad), file transfer/other profiles only if explicitly implemented; pairing keys stored restricted and no scanning when disabled
  - [ ] **Ethernet and network details:** link status, DHCP or static IPv4, DNS settings, proxy/VPN hooks only if later designed, network diagnostics, data-usage/metering view, hotspot/tethering only if explicitly designed and secured
  - [ ] **Desktop integration:** Wi-Fi/Bluetooth/airplane-mode indicators and quick toggles in the panel and Settings, connection notifications, per-network details and forget/connect actions
  - [ ] **Connectivity security:** WPA2/WPA3 via upstream audited crypto, firewall/default-deny enforcement, per-app network allow/deny rules, Bluetooth pairing security review, wireless attack-surface review and firmware/license provenance review; no custom cryptography
  - [ ] **Phase 9 acceptance tests:** isolated QEMU network with emulated NIC and virtual Wi-Fi/Bluetooth where available; WPA2/WPA3 connect/disconnect, wrong-credential rejection, per-app network allow/deny and firewall denial, Bluetooth pair/trust/remove, airplane-mode off state, credential-not-logged checks; then physical hardware validation in the Phase 6B per-model matrix. No connectivity support is claimed until QEMU and physical evidence exist

| Phase | Name | Scope | Status |
| --- | --- | --- | --- |
| 1 | M1 bring-up | Pinned upstream Linux kernel, NEXORA freestanding PID 1 in initramfs, UEFI-bootable ISO, QEMU/OVMF boot test, GDB debug test, baseline hardening, docs | ✅ **Done / implemented and verified** (2026-12-23) |
| 2 | Boot chain and base system | Signed EFI-stub kernel image with Secure Boot verification (OVMF + NEXORA dev PK/KEK/db), stage 1 initramfs switch-root to persistent NEXORA ext4 root filesystem, NEXORA freestanding system/service manager (PID 1) with oneshot + supervised daemon services and restart handling | ✅ **Done for implemented scope** (2026-12-23); ⬜ full UKI container, installer, FDE/LUKS2 + Argon2id deferred |
| 3 | NEXORA userland | Argon2id authentication/login, base CLI + shell, application sandbox policy foundation (Landlock + seccomp), deterministic BLAKE2b-256 `.nxp` package format + package manager, PID-1-inherited default-deny network policy | ✅ **Done for implemented scope** (2026-12-24); ⬜ FDE/LUKS2 unlock flow and installer/partitioning deferred (host lacked cryptsetup tooling) |
| 4 | Applications and updates | Application runtime and SDK, per-app sandbox profiles, signed reproducible packages, signed atomic updates with rollback, NEXORA sample application; FDE/LUKS2 + installer if tooling available | ✅ **Done for implemented scope** (2026-12-24): signed packages, app runtime/SDK, signed atomic update/rollback and sample app; ⬜ **FDE/LUKS2 + installer still deferred** (same host tooling/kernel-config constraint) |
| 5 | Desktop experience | Graphical boot splash, graphical Argon2id login, desktop shell/compositor with built-in apps, freestanding CPU software rendering at 1280x720, QEMU startup/render/idle-memory benchmarks, serial-driven interaction for automated tests | ✅ **Done for implemented scope** (2026-12-25); ⬜ physical-hardware validation, keyboard/mouse/evdev input stack, externally sandboxed GUI apps, **FDE/LUKS2 + installer + production key custody deferred** |
| 6A | Installer and first-boot sign-in | Installer in the ISO: target disk selection, GPT EFI+ext4 layout, copy signed kernel EFI stub/rootfs to disk, UEFI boot entry, install-time username/Argon2id password setup, reboot from installed disk to splash → graphical login → desktop, automated QEMU install-boot-sign-in-persistence test | ⬜ **Planned (not started)**; QEMU acceptance first, then feeds the physical USB installer in 6B |
| 6B | Physical hardware enablement and real-hardware validation | USB xHCI/EHCI/UHCI + HID + mass storage, SATA/AHCI, NVMe, MMC, PCIe, evdev keyboard/touchpad, ACPI battery/power/thermal, GPU/DRM display plus integrated-only/CPU-only/framebuffer software-rendering paths, optional audio/Wi-Fi with firmware provenance review, module policy, Secure Boot production/MOK enrollment, FDE/LUKS2, physical USB installer, GPU-less/CPU-only acceptance test and named reference-laptop acceptance gate | ⬜ **Planned (not started)**; target 100% compatibility across the documented, tested x86_64 UEFI support matrix (laptops/desktops/mini-PCs/VMs, integrated-only/CPU-rendered/no-display headless); no blanket claim for untested hardware or unsupported platforms |
| 7 | Applications, browser and software ecosystem | Planned target browser **Brave** (Chromium-based), signed/sandboxed packaging, explicit per-app network policy, telemetry-off defaults, provenance/license review, input/audio/rendering prerequisites, browser acceptance tests; additional apps after baseline | ⬜ **Planned (not started)**; no browser or third-party software is installed in Phase 5 |
| 8 | Settings, Appearance and desktop completeness | Functional Settings hub, Appearance (light/dark, accents, wallpapers, fonts, layout, animations), macOS-inspired original UI/UX polish in the CPU software renderer, **TypeScript-based UI stack with planned React/TSX component layer on an approved sandboxed embeddable JS engine and custom native renderer—no Node.js/Electron/browser DOM**, desktop shell/window management (launcher, quick settings, notifications, workspaces, lock screen), accounts/session, input/display/sound/power/date-locale settings, accessibility, everyday system apps, privacy/security dashboard, graphical updates/recovery, end-to-end functional completeness and graceful hardware degradation | ⬜ **Planned (not started)**; Phase 5 Settings is a read-only status view, only teal/violet theme toggle exists, and no TypeScript/JS UI runtime is present yet |
| 9 | Connectivity: Wi-Fi, Bluetooth and networking | Upstream Wi-Fi/Bluetooth/Ethernet drivers + firmware provenance review, NEXORA network manager/DHCP/DNS/WPA2/WPA3 (no custom crypto), Wi-Fi settings (scan/connect/saved networks/MAC randomization/airplane mode), Bluetooth settings (pairing/trusted devices/audio/input), Ethernet/DNS/proxy options, firewall/per-app network permissions, connectivity acceptance tests | ⬜ **Planned (not started)**; Phase 5 has no Wi-Fi/Bluetooth/network stack, drivers or UI; requires Phase 6B hardware enablement and preserves default-deny/no-telemetry policy |

## Feature status at a glance (Phase 5 vs planned)

| Feature / need | Phase 5 actual status | Planned phase / target |
| --- | --- | --- |
| **Settings** | Only a read-only in-process **Settings view** showing display, logical layout, renderer, theme, compositor and input; no editable settings or persistence | **Phase 8** - functional Settings hub with search, categories, persistent user/system settings and reset |
| **Appearance** | Only teal/violet theme toggle via serial `t`; no wallpaper picker, light/dark mode, accent/font/icon/panel customization or accessibility theme controls | **Phase 8** - Appearance settings (light/dark/system, accents, wallpaper, fonts, icons, cursor, panel/dock layout, animations, high contrast) |
| **UI polish / design system** | Basic functional Phase 5 compositor and views; not yet a polished design system or macOS-inspired finish | **Phase 8** - original macOS-inspired polish (top bar, dock, unified Settings, refined typography/icons/window chrome, subtle depth/motion, polished login/lock/installer flows) that runs on CPU software rendering at 1280×720+ |
| **UI stack / languages** | Phase 5 desktop is freestanding C only; no TypeScript/JavaScript UI runtime, Node.js, Electron or browser DOM | **Phase 8** - TypeScript UI source with planned React/TSX component layer, host-side TS/React build tooling, signed UI bundles on approved sandboxed embeddable JS engine, native bridge to C compositor/services, no Node/Electron/browser shell |
| **GPU-less / CPU-only graphics** | Phase 5 uses EFI framebuffer + CPU software renderer only in QEMU; no physical integrated-only/no-GPU validation, no hardware display drivers, and no headless/no-display fallback test | **Phase 6B** - integrated-graphics/CPU-only/framebuffer paths and serial/headless fallback with physical acceptance test; **Phase 8** - lightweight polished UI under CPU-only rendering |
| **Broad hardware compatibility** | QEMU/OVMF x86_64 only; no physical hardware matrix or support list; no blanket compatibility guarantee | **Phase 6B** - per-model supported x86_64 UEFI matrix (laptops/desktops/mini-PCs/VMs, integrated/CPU-only/headless); target 100% of documented tested matrix, no claim for untested hardware or unsupported platforms (32-bit x86/ARM/legacy-BIOS-only) |
| **Functional completeness** | Phase 5 is a development desktop with static in-process views and many deferred features; not every menu/setting/app works | **Phases 6A-9** - end-to-end implementation + acceptance evidence; definition of done = no dead controls/placeholders in shipped features, settings persist, absent hardware degrades gracefully |
| **Wi-Fi** | Not supported: no Wi-Fi driver/firmware, no `cfg80211`/supplicant/network stack, no UI; image boots with `-nic none` and default-deny network | **Phase 6B** drivers/firmware + **Phase 9** Wi-Fi settings/network manager (WPA2/WPA3, scan/connect, saved networks, airplane mode, no custom crypto) |
| **Bluetooth** | Not supported: no Bluetooth HCI/controller driver/firmware, no pairing stack, no UI | **Phase 6B** drivers/firmware + **Phase 9** Bluetooth settings (pairing, trusted devices, audio/input profiles, airplane mode) |
| **Sound / audio** | No audio stack or audio settings (`CONFIG_SOUND`/`CONFIG_SND` unset) | **Phase 6B** drivers + **Phase 8** volume/devices/per-app audio settings |
| **Display / GPU** | Basic EFI framebuffer + CPU software renderer at 1280x720; no hardware GPU/DRM drivers, no physical integrated-only/CPU-only test, no resolution/brightness/multi-monitor controls | **Phase 6B** GPU/DRM when available + integrated-only/CPU-only/framebuffer fallback and headless fallback; **Phase 8** display settings |
| **Power / battery / thermal** | No battery/AC/thermal/power UI; minimal ACPI core only | **Phase 6B** ACPI drivers + **Phase 8** power/battery/suspend settings |
| **Keyboard / mouse / touchpad** | Desktop is driven by line-oriented serial commands; no evdev/input drivers or UI settings | **Phase 6B** input stack + **Phase 8** input settings |
| **Accounts / session** | Fixed development credentials; login/logout only; no account management UI | **Phase 6A** install-time account setup + **Phase 8** account/session management UI |
| **Everyday apps** | Built-in Welcome, Files, Terminal, Settings, About views are in-process/static; no real file manager/editor/media apps | **Phase 8** real file manager, terminal emulator, editor, archive/image/media/calculator, screenshot/recorder, system monitor, disk/storage, update/recovery UI |
| **Notifications / shell** | Static panel/dock/status line; no notification center, quick settings, launcher search, workspaces, window move/resize/snap or lock screen | **Phase 8** desktop shell/window management and notifications |
| **Accessibility / locale** | No accessibility features or locale/timezone/keyboard-layout settings | **Phase 8** accessibility, date/time, language/region and keyboard settings |
| **Browser** | None installed; no browser runtime, network, audio, input or GPU support | **Phase 7** - target browser **Brave** (not started, requires runtime/sandbox/network/input/audio/rendering work) |
| **Installer / physical hardware** | No installer; QEMU-only virtio-blk/EFI fb/serial; no real disk/USB/NVMe/SATA/GPU drivers | **Phase 6A** installer/first-boot sign-in; **Phase 6B** physical hardware and reference-laptop validation |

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
- `/usr/bin/nexora-desktop` - desktop shell/compositor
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
**Brave** (see the browser plan below and Phase 7); it is not implemented or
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

**Future phases:** native NEXORA system/userland code in Phases 6A/6B/8/9 is
expected to continue in freestanding C with upstream-kernel C/assembly and host
Bash/Python/Make tooling. **Phase 8 plans TypeScript as the UI source language**
(with React/TSX as the planned component layer): TypeScript/React are compiled
and bundled on the host in WSL2, and the signed UI bundle is executed on-device
by an approved embeddable JS engine compiled into NEXORA with Landlock+seccomp
sandboxing, memory/CPU quotas, no direct hardware/filesystem/network access by
default, no telemetry and a narrow native bridge to the C compositor/settings/
services—no Node.js, Electron, Chromium or browser DOM as the OS shell.
Brave/Chromium integration (Phase 7, not started) would introduce upstream
C++/web-technology components only under a future approved
build/provenance/sandbox plan; no browser code or toolchain is present now.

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
  upstream third-party code (for example Brave/Chromium in Phase 7) after the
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
**Phase 7** and requires:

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

- `tests/qemu_m5_test.py`: PASS in 16.3 s (QEMU TCG, 2 vCPU, 2048 MB, Secure
  Boot OVMF, VGA EDID 1280x720; signed ISO 101,042,176 bytes, desktop rootfs
  64 MB):
  - splash rendered in 31 ms and held 2500 ms; desktop ready at 11.07 s after
    boot start;
  - 18 render timings recorded, max 81 ms per frame (budget 1000 ms);
  - idle memory from `/proc/meminfo` at desktop ready: used 48,776 kB
    (~47.6 MiB) of 2,009,152 kB total (budget 512 MB);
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
- **Brave browser and third-party software** — planned as **Phase 7** above:
  no browser or third-party desktop application is installed in Phase 5. Brave
  is the target browser but is not yet integrated, sandboxed, packaged or
  tested; it requires a runtime/architecture decision, network/input/audio/
  rendering prerequisites, signed packaging/updates, provenance/license review
  and resource-budget validation.
- **Settings, Appearance and everyday desktop features** — planned as
  **Phase 8** above: no functional Settings hub, Appearance/theme editor,
  wallpaper/font/icon/panel customization, window management/workspaces,
  notification center/quick settings, accessibility options, locale/timezone
  UI, account management UI, sound/battery/display settings, or real everyday
  apps (file manager, editor, archive/image/media tools, system monitor,
  software center) exist yet. The Phase 5 Settings view is read-only and only
  the teal/violet theme toggle exists.
- **Wi-Fi, Bluetooth and networking** — planned as **Phase 9** above:
  no Wi-Fi or Bluetooth drivers/firmware, HCI/wireless stack, network
  manager/DHCP/DNS/WPA2/WPA3 supplicant, firewall/per-app network permission
  UI, Ethernet configuration, Wi-Fi/Bluetooth settings or airplane mode exist
  yet. Phase 5 has no network stack exposed and boots with `-nic none`;
  implementing connectivity must preserve default-deny networking, explicit
  user-initiated connections, no telemetry, no custom crypto and
  firmware/license provenance review.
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
- Full structured PE/COFF unified kernel image (UKI) with production key
  custody, A/B system slots, boot-failure auto rollback/recovery and
  anti-rollback freshness.
- Broader application sandbox broker/IPC mediation/resource limits and
  additional NEXORA applications beyond the built-in desktop apps and SDK
  sample `welcome`.

## Non-goals until later phases

- Running `.exe` or macOS applications (not promised; inspiration only, no
  Windows/Apple code)
- Using an existing distribution as the OS base (prohibited; WSL2 Ubuntu is
  build tooling only)
- Telemetry or network-enabled services
- Custom cryptography

## Budgets to validate across phases

| Budget | Target | Status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | Phase 5: 101,042,176 bytes (~101 MB / 96 MiB, includes 64 MB ext4 root image) |
| Idle RAM (full OS) | <= 512 MB | Phase 5 desktop under QEMU/OVMF TCG at 1280x720: 48,776 kB (~47.6 MiB) used of 2,048 MB total via `/proc/meminfo` at desktop ready |
| Minimum RAM | 2 GB (4 GB recommended) | Boot/debug/M3/M4/M5 tests use 2 GB |
| Storage | 16 GB min (32 GB recommended) | Root image is 64 MB; installer/partition layout deferred |
| Display | 1280x720 software rendering | Phase 5: verified 1280x720 splash/login/desktop frames in QEMU via freestanding CPU software renderer (max observed frame render 81 ms under TCG) |
| Browser (planned Brave) | Must fit lightweight budgets and 2 GB RAM / 1280x720 target | Not measured: no browser installed in Phase 5; required Phase 7 validation before any claim |
| Settings/Appearance and everyday apps (planned Phase 8) | Must fit 2 GB RAM / 1280x720 target and <= 2 GB ISO | Not measured: Phase 5 has only read-only Settings/static views and teal/violet toggle; required Phase 8 validation |
| Connectivity (planned Wi-Fi/Bluetooth, Phase 9) | Must fit 2 GB RAM / ISO <= 2 GB with explicit firmware/driver footprint review | Not measured: no Wi-Fi/Bluetooth drivers, firmware or UI in Phase 5; required Phase 9 validation |
| GPU requirement | None for desktop: integrated CPU graphics (Intel/AMD iGPU) and pure CPU software rendering at 1280x720+ are required paths; discrete GPU acceleration optional; no-display systems fall back to serial/headless | Phase 5 uses EFI framebuffer + CPU software renderer in QEMU only; physical integrated-only/no-GPU and no-display headless validation required in Phase 6B |
| UI polish and responsiveness (planned Phase 8) | Original macOS-inspired polish; no dead controls; target ≤33 ms/frame (30 fps) for standard 1280x720 UI interactions with reduced-motion/low-end mode on CPU-only rendering | Phase 5 baseline in QEMU TCG: max observed frame render 81 ms; Phase 8 must optimize and measure on reference dual-core/2 GB RAM and physical integrated/CPU-only systems |
| TypeScript UI stack (planned Phase 8) | TypeScript UI source with planned React/TSX component layer; approved embeddable JS engine, signed UI bundles, sandboxed with no network/telemetry by default; must fit 2 GB RAM, ISO ≤2 GB and 1280×720 CPU-only rendering | Not present/measured in Phase 5; Phase 8 must pin compiler/TS/React/engine provenance, measure engine+bundle size and runtime/frame overhead, prove sandbox isolation and fall back to a lighter TypeScript UI layer if React exceeds budgets |
| Hardware compatibility | Target 100% compatibility across the documented, tested x86_64 UEFI support matrix (laptops, desktops, mini-PCs, VMs; integrated-only, discrete-GPU, CPU-rendered and no-display headless fallback) | Not verified: QEMU/OVMF only in Phase 5; per-model matrix in Phase 6B; no claim for untested hardware or 32-bit x86/ARM/legacy-BIOS-only platforms |
| Functional completeness | 100% of shipped features work end-to-end and persist; no placeholders/dead controls; explicit errors and recovery | Not met in Phase 5: several views/settings are read-only or deferred and many subsystems are absent; tracked across Phases 6A-9 |
| Security completeness | 100% of hard security requirements enforced and tested by default | Not complete in Phase 5: FDE/LUKS2, installer, production key custody, GUI app sandbox broker, anti-rollback/A-B slots and settings/connectivity permissions remain deferred (Phases 6A/6B/8/9) |
| Security | Signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed atomic updates, default-deny network, no telemetry, no custom crypto | Phase 5 adds graphical Argon2id login with uid 1000 desktop handoff, root-only framebuffer access, signed boot/Secure Boot dev workflow + integrity lockdown, Landlock/seccomp sandbox with per-app profiles, Ed25519-signed NXPKG2 packages + signed NXUPD1 atomic updates, inherited seccomp default-deny network; **FDE/LUKS2, installer, production key custody and A/B slots deferred**; no telemetry; no custom crypto; tracked in `docs/security.md` |

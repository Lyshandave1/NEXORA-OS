# system/ - NEXORA freestanding userspace (Phase 5)

This directory contains NEXORA-owned, libc-free userspace code that runs on
the persistent root filesystem after the initramfs stage 1 switch-root. Every
binary is compiled statically with `-ffreestanding -nostdlib -no-pie
-fno-stack-protector -fno-builtin -mno-red-zone`, audited by
`scripts/build-system.sh` for no dynamic loader and no undefined symbols, and
installed into the ext4 root image by `scripts/build-rootfs.sh`.

- `include/nexora_user.h` - shared header-only freestanding runtime: raw Linux
  x86_64 system calls, string/memory/file/process helpers and text console I/O.
- `include/nexora_argon2.h`, `include/nexora_seccomp.h`,
  `include/nexora_landlock.h`, `include/nexora_pkgfmt.h` - Argon2id/PHC,
  seccomp-BPF, Landlock and signed-container helpers.
- `include/nexora_gfx.h`, `include/nexora_font5x7.h` - original Phase 5
  fbdev CPU software renderer (1280x720 logical canvas, 16/24/32 bpp,
  gradients/rounded rects/circles/rings/text) and original NEXORA 5x7 font.
- `manager/nexora_init.c` - system manager (PID 1 after switch-root): mounts
  runtime filesystems/securityfs/efivarfs, installs the inherited default-deny
  network seccomp-BPF policy, prints the banner, runs oneshot services
  (`boot-report`, `splash`), closes the framebuffer console after oneshots,
  starts/supervises daemons (`heartbeat`, `restart-probe`, `login`) and restarts
  them when they exit.
- `services/` - oneshot `nexora_boot_report.c` and daemons
  `nexora_heartbeat.c` / `nexora_restart_probe.c`.
- `auth/` - `nexora_passwd.c` Argon2id PHC helper and `nexora_login.c`: selects
  `/etc/nexora/session.conf` (`desktop` default or `shell`), renders the
  graphical login screen on `/dev/fb0` while reading credentials from the
  serial console without echo, drops to the account uid/gid and execs
  `/usr/bin/nexora-desktop` (passing the framebuffer as fd 3) or
  `/usr/bin/nexora-sh`; falls back to text if fb setup fails.
- `desktop/nexora_splash.c` - oneshot graphical boot splash (`nexora-splash`).
- `desktop/nexora_desktop.c` - desktop shell/software compositor
  (`nexora-desktop`, runs as uid 1000): teal/violet themes, panel, dock,
  composited windows, built-in Welcome/Files/Terminal/Settings/About views,
  line-oriented serial command loop, render/idle-memory/exit logging.
- `shell/nexora_sh.c` - base CLI and interactive shell.
- `sandbox/nexora_sandbox.c`, `sandbox/nexora_probe.c` - Landlock + seccomp
  sandbox launcher and verification probe.
- `pkg/nexora_pkg.c` - signed `NXPKG2` verify/install/list package manager.
- `apps/nexora_app.c` - per-app sandbox profile runtime (`nexora-app`).
- `update/nexora_update.c` - signed `NXUPD1` atomic update/rollback tool.

Deferred beyond this phase: FDE/dm-crypt, installer, production keys,
keyboard/mouse/evdev input, GPU/DRM acceleration, external sandboxed GUI apps,
and physical laptop drivers/hardware validation. The userspace has no USB,
SATA/AHCI, NVMe, MMC, ACPI battery/power, audio or Wi-Fi/Bluetooth support —
those are kernel drivers and are planned with the installer, Secure Boot
enrollment and a per-model laptop test matrix in roadmap Phase 6A/6B. Current
verification is QEMU/OVMF only; no installer program or installed-OS physical
boot flow exists yet. 100% compatibility across all laptop brands and ports is
not claimed. No browser or third-party desktop application is installed;
**Brave is the planned target browser** (roadmap Phase 7, not integrated) and
would require a runtime/sandbox/signing approach compatible with this
freestanding userspace. Functional Settings/Appearance, desktop shell/window
management, accessibility, accounts UI, everyday system apps and
sound/display/power/input settings are planned for roadmap Phase 8; Wi-Fi,
Bluetooth, Ethernet, network manager/WPA2/WPA3, airplane mode and per-app
network permissions are planned for roadmap Phase 9. Neither is implemented in
Phase 5 (the built-in Settings view is read-only and only teal/violet theme
toggle exists). See `docs/architecture.md`, `docs/security.md` and
`docs/roadmap.md`.

# NEXORA OS architecture (Phases 1–6A + 6B/7/8/10 QEMU baselines)

> **2026-12-25 architecture update:** On top of the Phase 5 desktop baseline
> documented below, this repository now also includes:
> - **Phase 6A (`system/installer/nexora_install.c`, `init/nexora_init.c`):**
>   freestanding GPT + 40 MiB FAT32 ESP + signed `EFI/BOOT/BOOTX64.EFI` + ext4
>   rootfs installer with Argon2id user enrollment and UEFI `Boot0001` creation
>   via `efivarfs`; stage 1 initramfs auto-discovers `/dev/vda2`,
>   `/dev/nvme0n1p2`, `/dev/sda2`, raw `/dev/vda`, or live ISO `/dev/sr0` +
>   `/dev/loop0`.
> - **Phase 6B (QEMU controller baseline):** kernel enables NVMe, SATA/AHCI,
>   USB xHCI/EHCI/HID/storage, `evdev` keyboard/mouse, ACPI battery/AC/button/
>   thermal, DRM/simpledrm, CMOS RTC, `pstore`, local-only bounded
>   `/var/log/nexora-boot.log`, and verified `-vga none` headless fallback.
> - **Phase 7 (connectivity baseline, `system/net/nexora_net.c`):** Ethernet
>   drivers (`virtio_net`, `e1000e`), Root CA anchor (`/etc/nexora/certs/ca-bundle.crt`),
>   RTC reporting, airplane mode, and persistent per-app network allowlist
>   (`/etc/nexora/network.conf`) while PID 1's inherited seccomp-BPF filter
>   keeps default-deny networking enforced.
> - **Phase 8 (UI & Settings baseline, `system/desktop/nexora_desktop.c`,
>   `system/include/nexora_gfx.h`):** double-buffered RAM backbuffer,
>   alpha-blended glass panels, macOS-inspired window chrome and 6-app Dock,
>   persistent Settings Hub (`$HOME/.config/nexora/settings.conf` with
>   Light/Dark, 4 accents, 4 wallpapers, High Contrast, Reduced Motion), live
>   ext4 Files browser, Calculator, System Monitor RAM bar, and Lock Screen.
> - **Phase 10 (hardening baseline):** `nexora-update` anti-rollback version
>   enforcement, deterministic `KBUILD_BUILD_TIMESTAMP` kernel builds, and
>   optional `NEXORA_RELEASE=1` KASLR.
> - **Still deferred:** physical-laptop validation, FDE/LUKS2, production HSM
>   key custody, Wi-Fi/Bluetooth radios + WPA2/WPA3 supplicant, TypeScript/React
>   JS runtime, external GUI IPC broker, Brave browser (Phase 9), full PE/COFF
>   UKI and A/B slots. See [roadmap.md](roadmap.md).

NEXORA OS is an independent Linux distribution assembled from an unmodified,
pinned upstream Linux kernel and NEXORA-owned userspace and system software.
"Independent" means the OS does not derive from Ubuntu, Debian, Fedora, Arch
or any other existing distribution: no distribution rootfs, package set,
init system or userspace source is used or shipped. Upstream Linux and the
pinned third-party libraries (PHC Argon2 reference `CC0-1.0 OR Apache-2.0`,
linked into NEXORA auth/package/update binaries; TweetNaCl `20140427` public
domain, linked into NEXORA package/update binaries for Ed25519 verification)
are the only third-party runtime components, alongside NEXORA-owned files
built in this repository.

## Design principles

- **Upstream Linux, pinned.** NEXORA uses a released kernel.org Linux kernel
  and tracks its resolved configuration in Git.
- **Own userspace.** The stage 1 initramfs `/init`, the system manager
  (PID 1 after switch-root), all services, Phase 3/4 userland (login,
  shell, sandbox, package manager, passwd helper, per-app runtime, update
  tool) and the sample app, and the Phase 5 desktop (splash, login UI,
  compositor, software renderer and built-in apps) are NEXORA source,
  freestanding, using raw Linux x86_64 system calls and no C library.
- **Lightweight first.** Target machines include dual-core x86-64 systems with
  2 GB RAM minimum (4 GB recommended), 16 GB storage minimum (32 GB
  recommended), and 1280x720 displays with software rendering.
- **Security is a hard requirement.** The product requirements are signed
  boot/UKI, Secure Boot support, full-disk encryption (dm-crypt/LUKS2 with
  Argon2id), Argon2id authentication, application sandboxing, signed atomic
  updates, default-deny networking, no telemetry, and no custom cryptography.
  Phases 2-5 implement a signed Secure Boot path, always-on integrity lockdown,
  Argon2id authentication/login, a Landlock+seccomp sandbox with per-app
  profiles, Ed25519-signed reproducible packages, signed atomic update apply/
  rollback, and a PID-1-inherited default-deny network policy, plus a
  freestanding 1280x720 software-rendered splash/login/desktop experience; FDE,
  the installer and production key custody remain future work. See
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
NEXORA boot splash         (implemented Phase 5: oneshot software-rendered /dev/fb0)
        |
        v
NEXORA login               (implemented Phase 5: graphical Argon2id login over serial input)
        |
        v
NEXORA desktop + apps      (implemented Phase 5: compositor + built-in in-process apps)
```

The first screen on real hardware is the OEM UEFI firmware logo. It is drawn
by the firmware and is **not controlled by NEXORA OS**. The target boot flow
above is implemented for QEMU/OVMF with a CPU software renderer; keyboard/mouse
input, GPU acceleration and physical-hardware validation remain deferred.

Phase 3-5 runs the same text-mode Secure Boot path underneath that experience
and adds the desktop, Argon2id login, shell, sandbox, signed packages, per-app
profiles and signed atomic updates:

```
OEM UEFI firmware / OVMF Secure Boot (NEXORA development PK/KEK/db enrolled)
        |
        v
Verify EFI/BOOT/BOOTX64.EFI signature against db
        |  (unsigned image => Access Denied)
        v
Signed Linux 6.18.70 EFI stub kernel image
(built-in fixed command line + embedded NEXORA stage 1 initramfs; no bootloader)
        |
        v
/init (stage 1 nexora-init) mounts devtmpfs/proc/sysfs
        |
        v
Mount ext4 root filesystem from /dev/vda (virtio-blk) on /newroot
        |
        v
Move pseudo-filesystems, MS_MOVE + chroot into new root, exec /sbin/nexora-init
        |
        v
NEXORA system manager: mount /run,/tmp tmpfs + securityfs/efivarfs
        |
        v
Install inherited default-deny network seccomp-BPF filter (before any child)
        |
        v
Text banner, oneshot boot-report, oneshot splash (fb0), close framebuffer console
        |
        v
Daemons heartbeat + restart-probe + login; NEXORA SYSTEM READY (serial)
        |
        v
PID 1 supervision loop (wait4 reaping + daemon restart)
        |
        v
nexora-login (Argon2id; session.conf=desktop => graphical login on fb0)
   | desktop session: drop gid/uid 1000 -> nexora-desktop (+fb as fd 3)
   |   -> splash/login desktop shell, compositor, built-in apps; serial cmds
   | shell session (or fb open failure): drop gid/uid -> nexora-sh
        |  nexora-pkg (signed NXPKG2 verify/install/list)
        |  nexora-app run <app> (profile -> Landlock + seccomp -> app)
        |  nexora-update apply|rollback|status (root-only signed NXUPD1 txn)
        |  nexora-sandbox (ad-hoc Landlock + seccomp)
```

## Phase 2 components

### Kernel (`kernel/`)

- Pin: `kernel/source.lock` - Linux `6.18.70`, kernel.org tarball URL and
  SHA-256 `92226180b2aebb92a50e71842f84d94d032ac5bbca38adbb9fd975ddeba4c31c`.
- Seed fragment: `kernel/config/nexora-x86_64.fragment` - human-edited
  Kconfig requests (architecture, initramfs, UEFI stub, consoles, storage,
  security, hardening).
- Resolved config: `kernel/config/nexora-x86_64.config` - generated via
  `allnoconfig` + `olddefconfig` from the fragment and tracked in Git. It is
  machine-neutral (`CONFIG_INITRAMFS_SOURCE=""`; the build tree substitutes the
  absolute WSL cache path at build time).
- Built-in kernel command line (fixed with `CONFIG_CMDLINE_OVERRIDE=y`):
  `quiet loglevel=3 console=ttyS0,115200 console=tty0 vt.global_cursor_default=0`.
- Phase 2 config includes: x86_64, SMP, built-in initramfs, ELF/script
  binfmt, EFI + EFI stub, ACPI/PCI, virtio-pci + virtio-blk, ext4, devtmpfs,
  procfs, sysfs, tmpfs, VT + framebuffer console, EFI framebuffer, 8250
  serial console, 8x16 font, efivarfs, securityfs. Phase 3 adds
  `CONFIG_SECCOMP=y`, `CONFIG_SECCOMP_FILTER=y`, `CONFIG_SECURITY_LANDLOCK=y`,
  and — only as kernel build dependencies for seccomp-BPF and the network core
  — `CONFIG_NET=y` + `CONFIG_INET=y` with IPv6/MPTCP/UNIX/PACKET/NETDEVICES/
  NIC drivers/`VIRTIO_NET` disabled. No usable network stack is exposed; the
  enforced default-deny policy is the PID-1-inherited seccomp filter described
  below.
- Hardening baseline: no loadable modules (`CONFIG_MODULES` unset), no
  `/dev/mem` (`CONFIG_DEVMEM` unset), strict kernel RWX, CPU mitigations,
  stack protector strong, hardened usercopy, FORTIFY_SOURCE, init-on-alloc,
  `SECURITY` + `SECURITY_DMESG_RESTRICT` + Yama, and the lockdown LSM forced
  to integrity mode (`CONFIG_LOCK_DOWN_KERNEL_FORCE_INTEGRITY=y`).
- Deliberately not enabled: KASLR (`CONFIG_RANDOMIZE_BASE` unset), so GDB
  breakpoint addresses are deterministic and match `System.map`.
  `tests/qemu_debug_test.py` fails explicitly if KASLR is turned on without
  updating the debugger workflow.
- Minimal network surface: no protocol families beyond the minimal IPv4 core
  required by the `CONFIG_NET`/`CONFIG_INET` build dependency (IPv6, MPTCP,
  UNIX, PACKET off), no network device drivers/NIC support, no GPU drivers
  beyond the EFI framebuffer, no sound, no module loading.
- Kernel bzImage is ~3.8 MB (3.6 MiB). Kernel source is unmodified; only configuration
  and embedded initramfs differ.

### Stage 1 initramfs (`init/nexora_init.c`, `scripts/build-init.sh`)

The initramfs is intentionally tiny (~12 KB archive): `/init`, mount-point
directories (`/dev`, `/proc`, `/sys`, `/tmp`, `/newroot`) and nothing else.

Stage 1 `nexora-init` is freestanding (no libc, static ELF64, raw syscalls):

1. Mounts `devtmpfs`, `procfs`, `sysfs` and opens `/dev/ttyS0` + `/dev/tty0`.
2. Resolves root device: default `/dev/vda`, overridable with
   `nexora.root=<device>` on the kernel command line (parsed from
   `/proc/cmdline`; not usable in Phase 2 tests because the built-in command
   line is fixed, but useful for later flexible images).
3. Waits up to 5 s for the root device to appear and mounts it as ext4 on
   `/newroot`.
4. Moves `/dev`, `/proc`, `/sys` into `/newroot`, moves the new root mount
   over `/`, `chroot`s and `chdir`s to `/`.
5. Executes `/sbin/nexora-init` with a minimal environment. Any failure logs
   a diagnostic to serial + framebuffer and powers off via reboot syscall.

The stage 1 build audits the ELF for no dynamic loader and no undefined
symbols and packs a deterministic newc cpio archive with normalized modes.

### Persistent root filesystem (`rootfs/`, `system/`, `scripts/build-rootfs.sh`)

`scripts/build-rootfs.sh` builds a 64 MB ext4 filesystem (fixed UUID, label
`NEXORA_ROOT`) from:

- `rootfs/` overlay: `/etc/nexora-release`, `/etc/nexora/services.conf`,
  probe fixtures (`/etc/nexora/probe-allowed`, `probe-denied`), and the
  generated `/etc/nexora/users.conf` (0600, development Argon2id accounts);
- compiled freestanding binaries:
  - `/sbin/nexora-init` - system manager (PID 1 after switch-root);
  - `/sbin/nexora-login` - Argon2id serial-console login daemon (Phase 3);
  - `/usr/bin/nexora-passwd` - Argon2id PHC hash/verify helper (build + admin);
  - `/usr/bin/nexora-sh` - base CLI + interactive shell (Phase 3);
  - `/usr/bin/nexora-sandbox` - Landlock + seccomp sandbox launcher;
  - `/usr/bin/nexora-probe` - sandbox/network policy verification helper;
  - `/usr/bin/nexora-pkg` - signed `NXPKG2` verify/install/list package manager;
  - `/usr/bin/nexora-app` - per-app profile sandbox runtime (Phase 4);
  - `/usr/bin/nexora-update` - signed `NXUPD1` atomic update/rollback tool
    (Phase 4);
  - `/usr/bin/nexora-desktop` - Phase 5 desktop shell/software compositor
    (`nexora_desktop.c`), started as uid 1000 with the framebuffer as fd 3;
  - `/usr/libexec/nexora-boot-report` - oneshot boot report;
  - `/usr/libexec/nexora-splash` - Phase 5 oneshot graphical boot splash;
  - `/usr/libexec/nexora-heartbeat` - heartbeat daemon;
  - `/usr/libexec/nexora-restart-probe` - supervision restart probe daemon;
- signed `.nxp` packages under `/var/lib/nexora/packages/`
  (`nexora-hello-1.0.nxp`, `nexora-app-welcome-1.0.nxp`);
- `/etc/nexora/update.pub` - development Ed25519 public verification key
  (private key stays only in WSL cache);
- signed update bundle and negative fixtures under
  `/var/lib/nexora/updates/` (`nexora-update-1.1.nxu`,
  `nexora-update-1.1-tampered.nxu`, `nexora-hello-1.0-tampered.nxp`);
- empty directories `/dev`, `/proc`, `/sys`, `/run`, `/tmp` (1777),
  `/root` (0700), `/home/nexora` (1000:1000, 0755), `/etc/nexora/apps`,
  `/var/lib/nexora/packages`, `/var/lib/nexora/updates`, `/var/log`.

Ownership is normalized to root:root (except `/home/nexora` 1000:1000) inside
a `fakeroot` session; `mke2fs` populates the image from the staged directory;
`e2fsck -fn` must report the image clean. No host libc, distribution packages
or host `/usr` files are copied. The image is attached as a writable
virtio-blk disk in QEMU; the build artifact itself is never modified by tests
(tests use a temp copy).

`scripts/build-rootfs.sh` produces two variants from the same binaries:
- `build/nexora-rootfs.ext4` with `/etc/nexora/session.conf` = `desktop`
  (the default rootfs carried in the ISO; boots to graphical splash/login and
  desktop);
- `build/nexora-rootfs-shell.ext4` with `session.conf` = `shell` (used by the
  M2 screenshot check, M3/M4 regression tests and Debug GDB test to retain the
  original text login/shell path).

### NEXORA freestanding userspace (`system/`)

- `system/include/nexora_user.h` - header-only runtime shared by all binaries:
  raw x86_64 syscall wrappers, memory/string helpers, file I/O, console I/O,
  process waiting, mount/fork/exec helpers.
- `system/manager/nexora_init.c` - the NEXORA system manager:
  - mounts `devtmpfs`, proc, sys, tmpfs `/run` and `/tmp` (already present
    pseudo-filesystems may return EBUSY; non-fatal), creates `/run/nexora`,
    mounts `securityfs` at `/run/nexora/security` and `efivarfs` at
    `/run/nexora/efivars` for Secure Boot/lockdown observation;
  - sets hostname `nexora` and installs the default-deny network seccomp-BPF
    filter (inherited irreversibly by all children, including services and
    sandboxed apps) before spawning anything;
  - clears the framebuffer terminal, prints `/etc/nexora-release`, kernel
    uname and manager identity;
  - parses `/etc/nexora/services.conf` lines:
    `<name> <oneshot|daemon> <absolute-exec-path>`;
  - runs all oneshot services sequentially to completion;
  - starts daemon services and records their PIDs;
  - prints `NEXORA SYSTEM READY`;
  - loops forever reaping children; when a tracked daemon exits, logs its
    status and restarts it.
- `system/services/nexora_boot_report.c` - oneshot:
  - increments `/var/lib/nexora/boot-count` using write-temp + rename + sync
    (persistent across boots);
  - reports kernel, root filesystem/fstype/options from `/proc/mounts`,
    Secure Boot state read from the `SecureBoot` efivar, and active lockdown
    level read from securityfs;
  - all lines are prefixed `NEXORA-BOOT-REPORT: ` and written to serial and
    framebuffer.
- `system/services/nexora_heartbeat.c` - daemon: logs its PID and rewrites
  `/run/nexora/heartbeat` with a tick counter every second (tmpfs).
- `system/services/nexora_restart_probe.c` - daemon supervision proof:
  attempt 1 logs its start, sleeps 300 ms and exits 0; the manager must log
  the exit, restart it, and attempt 2 logs its stable state and sleeps
  forever.

### Phase 3 userland (`system/auth`, `system/shell`, `system/sandbox`, `system/pkg`)

- **Argon2id helper (`system/include/nexora_argon2.h`, `system/auth/nexora_passwd.c`,
  `system/auth/argon2_shims.c`).** Wraps the pinned PHC Argon2 reference
  `20190702` (fetched/verified by `scripts/fetch-argon2.sh`, compiled
  freestanding by `scripts/build-argon2.sh` with `ARGON2_NO_THREADS`). Provides
  Argon2id raw hashing and standard PHC encoding/parsing/verification for
  `m=16384,t=2,p=1`, 16-byte salt, 32-byte tag. `nexora-passwd` exposes
  `hash --salt <hex> --m --t --p <password>` and `verify` for build/dev use.
- **Login (`system/auth/nexora_login.c`, `/sbin/nexora-login`).** A daemon
  service on the serial console: reads `<name>:<uid>:<gid>:<home>:<phc>` from
  `/etc/nexora/users.conf`, disables tty echo for password entry, verifies
  with Argon2id, drops gid/uid, `chdir`s to home, sets `HOME`/`USER`/`PATH`
  and execs `/usr/bin/nexora-sh`. Wrong credentials log
  `NEXORA-AUTH: login failed` and re-prompt; success logs
  `NEXORA-AUTH: login ok user=... uid=... gid=...`. Exit of the shell ends
  the daemon, which PID 1 restarts.
- **Shell and CLI (`system/shell/nexora_sh.c`, `/usr/bin/nexora-sh`).**
  Built-ins `help echo id whoami uname pwd cd ls cat mkdir rm clear exit/logout`,
  external commands resolved from `/usr/bin`, `/sbin`, `/usr/sbin`, `/bin`
  with `fork`/`execve`/`wait4`; prompts `<user>@nexora:<cwd>#` (root) or `$`.
- **Sandbox launcher (`system/sandbox/nexora_sandbox.c`, `/usr/bin/nexora-sandbox`).**
  Creates a Landlock ruleset with handled rights negotiated from the runtime
  ABI (verified ABI 7), adds path-beneath rules for `--ro` and `--rw`, sets
  `PR_SET_NO_NEW_PRIVS`, restricts self, then installs a seccomp-BPF filter
  (shared builder `system/include/nexora_seccomp.h`) returning `EPERM` for
  network, module, mount, reboot/kexec, keyring, namespace, ptrace, perf,
  BPF, userfaultfd and io_uring syscalls. Fails closed (exit 126) without
  executing the target if any step fails; logs
  `NEXORA-SANDBOX: policy applied landlock_abi=... seccomp=1`.
- **Probe (`system/sandbox/nexora_probe.c`, `/usr/bin/nexora-probe`).**
  Verification utility: prints uid/gid/uname, reads `/etc/nexora/probe-allowed`
  and `/etc/nexora/probe-denied`, and attempts `socket(AF_INET, SOCK_STREAM)`,
  reporting `errno` (seccomp returns 1/`EPERM`).
- **Package format and manager (`scripts/nxp_format.py`,
  `scripts/build-packages.py`, `system/include/nexora_pkgfmt.h`,
  `system/pkg/nexora_pkg.c`, `/usr/bin/nexora-pkg`).** Phase 4 upgraded `.nxp`
  to `NXPKG2`: a 64-byte Ed25519 signature (RFC 8032) prefix covering a
  deterministic body with a 60-byte big-endian header (magic `NXPKG2\n\0`,
  name/version/arch lengths, reserved=0, file count, payload length,
  BLAKE2b-256 payload digest), metadata, then sorted entries
  `(path_len, mode, data_len, path, data)`. Builder sorts entries and emits no
  timestamps/owner metadata; two builds with the same development key are
  byte-identical. `nexora-pkg verify` verifies the signature using pinned
  TweetNaCl `crypto_sign_open` with `/etc/nexora/update.pub`, then validates
  bounds and the BLAKE2b-256 digest (upstream BLAKE2b from the pinned Argon2
  tree); `install` (euid 0 only) checks safe paths under `/usr/` or
  `/etc/nexora/`, creates directories, writes atomically with requested modes,
  and updates `/var/lib/nexora/packages.db` idempotently; `list` prints the
  DB. Demo package: `/var/lib/nexora/packages/nexora-hello-1.0.nxp`
  (285 bytes).

### Phase 4 applications and updates (`system/apps`, `system/update`, `tools/nexora-sdk`, `applications/welcome`)

- **TweetNaCl and signing keys (`third_party/tweetnacl.lock`,
  `scripts/fetch-tweetnacl.sh`, `scripts/build-tweetnacl.sh`,
  `scripts/build-update-keys.sh`).** TweetNaCl `20140427` is fetched with
  SHA-256 verification and compiled freestanding to `tweetnacl.o` with
  function/data sections; `--gc-sections` drops unused keypair/randombytes
  code. A development Ed25519 key is generated once in
  `~/.cache/nexora-os/build/update-keys/update.key` (0600); only the matching
  public key is staged as `/etc/nexora/update.pub`. Signing at build time uses
  OpenSSL 3 (deterministic RFC 8032 signatures); host tests verify with
  OpenSSL; guest verification uses TweetNaCl.
- **Per-app runtime (`system/apps/nexora_app.c`, `/usr/bin/nexora-app`,
  shared `system/include/nexora_landlock.h`).** `nexora-app run <app> [args...]`
  reads root-owned `/etc/nexora/apps/<app>.conf`: `name=`, `exec=`, repeatable
  `ro=` and `rw=` (leading `~/` expanded using `HOME`). The exec path receives
  read/execute if not already covered; `rw` directories are created before
  confinement. Landlock (ABI 7 observed) and the per-app seccomp-BPF deny list
  are installed with `PR_SET_NO_NEW_PRIVS`; any failure exits 126 before exec.
  The launcher logs `NEXORA-APP: policy applied app=... landlock_abi=...
  seccomp=1 ro=... rw=... exec=...` and execs the app with minimal env.
- **SDK and sample app (`tools/nexora-sdk/`, `applications/welcome/`).**
  `build_app.py` reads an app manifest (`name`, `version`, `app`, `source`,
  `binary`, `profile`, `ro`, `rw`, `files`), compiles the source freestanding
  with `-DNEXORA_APP_VERSION="<ver>"`, audits no undefined symbols/no dynamic
  loader, generates the profile, and packages binary/profile/data through
  `build-packages.py` (signed `.nxp`). `build-app.sh` wraps this.
  `applications/welcome/nexora_welcome.c` reads its message, checks
  `/etc/nexora/users.conf` yields `EACCES`, checks `socket(AF_INET)` yields
  `EPERM`, writes `$HOME/.local/share/welcome/state.txt` atomically, and
  prints `NEXORA-WELCOME: version=... message=... denied=ok socket=blocked
  state=written`. Manifests: `app.json` (1.0 -> installed in image) and
  `app-1.1.json` (1.1 -> embedded in the update bundle).
- **Signed update bundles and tool (`scripts/build-updates.py`,
  `scripts/build-updates.sh`, `system/update/nexora_update.c`,
  `/usr/bin/nexora-update`).** `NXUPD1` bundle layout: 64-byte Ed25519
  signature over a deterministic body with magic `NXUPD1\n\0`, u16
  version_len, u16 reserved, u32 package_count, version, then sorted entries
  `(u32 name_len, u64 nxp_len, filename, signed package)`. The built bundle
  `nexora-update-1.1.nxu` (10589 bytes) carries `nexora-hello-1.1.nxp` and
  `nexora-app-welcome-1.1.nxp`. `nexora-update apply <file.nxu>` (root only)
  verifies the bundle signature, structure, filenames/versions and each
  embedded package signature/digest, plans actions (copy signed packages into
  `/var/lib/nexora/packages/`, write payload files, append DB rows, write
  `/var/lib/nexora/updates/state`), backs up all existing targets into
  `/var/lib/nexora/updates/txn/backups/<slot>` (0600), writes a 0600 journal
  `/var/lib/nexora/updates/txn/journal` (`<existed> <mode> <slot> <path>`),
  then atomically writes each action and syncs. On failure it runs rollback.
  `rollback` restores/removes targets from the journal and clears the
  transaction; `status` reports active version/pending/none. A tampered
  bundle fails with `NEXORA-UPDATE: error: signature verification failed`
  before any change. Update apply writes `NEXORA-UPDATE: applied
  version=1.1 packages=2 files=6 rollback=available`; rollback logs
  `NEXORA-UPDATE: rolled back files=10` in the test scenario.

### Phase 5 desktop (`system/desktop`, `system/include/nexora_gfx.h`, `nexora_font5x7.h`)

- **Freestanding software renderer (`system/include/nexora_gfx.h`)** - opens
  `/dev/fb0` with fbdev ioctls (`FBIOGET_VSCREENINFO`,
  `FBIOGET_FSCREENINFO`), `mmap`s the framebuffer and renders a 1280x720
  logical canvas centered in the active mode (16/24/32 bpp packing). Helpers
  cover gradients, rounded-rect fills/outlines, circles, rings, lines and
  bitmap text. `nx_gfx_open_fd` adopts an inherited framebuffer fd for the
  unprivileged desktop. `system/include/nexora_font5x7.h` is an original
  NEXORA 5x7 ASCII glyph table (no third-party font data).
- **Boot splash (`system/desktop/nexora_splash.c`, oneshot
  `/usr/libexec/nexora-splash`)** - runs after `boot-report`, renders the
  gradient wallpaper, brand card/rings, wordmark and progress bar to
  `/dev/fb0`, holds 2500 ms, logs
  `NEXORA-SPLASH: rendered width=... height=... bpp=... logical=1280x720
  render_ms=... hold_ms=2500`, then exits 0.
- **Graphical login (`system/auth/nexora_login.c`)** - reads the root-owned
  `/etc/nexora/session.conf` (`desktop` default, `shell` variant). In desktop
  mode it opens `/dev/fb0` before dropping privileges, draws each stage
  (`credentials`, `password`, `verifying`, `error`, `granted`) with
  `NEXORA-GUI: screen stage=... width=... height=... bpp=... logical=1280x720
  render_ms=...`, and reads line-oriented prompts from the serial console with
  the existing no-echo handling. On successful Argon2id verification it logs
  `NEXORA-AUTH: login ok ... session=desktop`, drops gid/uid to the account,
  clears `FD_CLOEXEC` on the framebuffer fd (fd 3) and execs
  `/usr/bin/nexora-desktop`; the uid 1000 desktop never opens `/dev/fb0`
  itself. If the framebuffer cannot be opened it falls back to the text
  session.
- **Desktop shell/compositor (`system/desktop/nexora_desktop.c`,
  `/usr/bin/nexora-desktop`)** - adopts inherited fd 3 (manual root launches
  may fall back to `/dev/fb0`), renders a top panel, dock, status line and a
  composited app window; built-in in-process views are Welcome, Files,
  Terminal, Settings and About with teal/violet themes. It logs
  `NEXORA-DESKTOP: compositor ready width=... height=... bpp=...
  logical=1280x720 uid=1000 app=welcome theme=teal frame=1 render_ms=...`,
  idle memory from `/proc/meminfo`, per-command
  `NEXORA-DESKTOP: draw frame=... app=... theme=... render_ms=...`, and
  `NEXORA-DESKTOP: exit frames=...` when quit. Commands are line-oriented on
  the serial console (`1..5` or app names, `0`/`close`, `t`/`theme`,
  `q`/`quit`); no kernel keyboard/mouse/evdev input stack is enabled in this
  phase.
- **PID 1 service handling** - `services.conf` orders `boot-report` oneshot,
  `splash` oneshot, then daemons `heartbeat`, `restart-probe`, `login`. After
  oneshots PID 1 closes its framebuffer console so runtime service/login
  logging goes to serial only and cannot overwrite the graphical UI; quitting
  the desktop makes `login` exit and PID 1 restarts it, redrawing the login
  screen.
- **Kernel display config** - `CONFIG_FB_DEVICE=y` is required alongside
  `CONFIG_FB_EFI=y`/`CONFIG_SYSFB=y` so `/dev/fb0` exists; the fragment and
  `scripts/build-kernel.sh` check enforce it.

### Signed boot and Secure Boot (`scripts/build-keys.sh`, `scripts/build-iso.sh`, `scripts/lib.sh`)

- Development key set generated once in
  `~/.cache/nexora-os/build/secureboot-keys/` (never in repo/ISO):
  RSA-3072 SHA-256 X.509 certs valid 3650 days for PK, KEK and db; db has
  codeSigning EKU. Development keys only; production key custody is future
  work.
- `scripts/build-iso.sh` signs the kernel EFI stub (`bzImage`) with
  `sbsign --key db.key --cert db.crt`, verifies with `sbverify --cert db.crt`,
  and embeds it as `EFI/BOOT/BOOTX64.EFI` in a 32 MB FAT16 El Torito image.
- ISO contents: EFI boot image, `NEXORA.txt` and `/nexora/rootfs.ext4`.
  Volume IDs: `NEXORA_OS` (signed `build/nexora.iso`) and
  `NEXORA_OS_UNSIGNED` (`build/nexora-unsigned.iso`, negative test only).
- The test/run tooling creates a per-run OVMF variable store from
  `/usr/share/OVMF/OVMF_VARS_4M.fd` using `virt-fw-vars`, enrolling the
  development PK/KEK/db and enabling Secure Boot, and boots with
  `/usr/share/OVMF/OVMF_CODE_4M.secboot.fd`.
- This is a signed kernel EFI-stub image containing kernel + initramfs +
  fixed cmdline; it is not yet a separately structured PE/COFF UKI file or a
  production key-enrollment flow.

### Build and test tooling (`scripts/`, `tests/`)

- `scripts/lib.sh` - shared paths, OVMF discovery (normal and Secure Boot),
  freestanding compile+audit helper, key generation and Secure Boot variable
  store creation.
- `scripts/setup-wsl.sh` - installs host-only build/test packages via apt.
- `scripts/doctor.sh` - checks required tools, both OVMF variants, KVM.
- `scripts/fetch-kernel.sh` - verified download and extraction into the WSL
  cache.
- `scripts/build-keys.sh` - generates/inspects the development key set.
- `scripts/build-init.sh` - compiles/audits stage 1 init and writes the
  deterministic initramfs cpio.
- `scripts/fetch-argon2.sh`, `scripts/build-argon2.sh` - verified fetch of
  pinned PHC Argon2 `20190702` into the WSL cache and freestanding object
  build (`argon2.o`, `core.o`, `ref.o`, `blake2b.o`).
- `scripts/fetch-tweetnacl.sh`, `scripts/build-tweetnacl.sh` - verified fetch
  of pinned TweetNaCl `20140427` into the WSL cache and freestanding
  `tweetnacl.o` build (used for Ed25519 verification).
- `scripts/build-update-keys.sh` + `ensure_update_keys` in `scripts/lib.sh` -
  development Ed25519 signing key/public key in the WSL cache.
- `scripts/build-system.sh` - compiles/audits the manager, services, Argon2id
  passwd/login, shell, sandbox, probe, package manager, app runtime, update
  tool, splash and desktop compositor (linking pinned Argon2/BLAKE2b/TweetNaCl
  objects with `--gc-sections`).
- `scripts/nxp_format.py`, `scripts/build-packages.py`,
  `scripts/build-packages.sh` - deterministic signed `NXPKG2` package builder
  + manifest (`build/packages/`); `--spec` JSON mode used by apps/updates.
- `scripts/build-apps.sh`, `tools/nexora-sdk/build_app.py`,
  `tools/nexora-sdk/build-app.sh` - compile/package the SDK sample app
  (`build/apps/nexora-app-welcome-1.0.nxp`, 1.1 staging in cache).
- `scripts/build-updates.py`, `scripts/build-updates.sh` - builds packages,
  apps, hello 1.1 fixture, the signed `NXUPD1` bundle
  (`build/updates/nexora-update-1.1.nxu`) and byte-tampered negative
  fixtures.
- `scripts/build-rootfs.sh` - runs updates/dependency builds, stages overlay +
  binaries (including splash/desktop) + signed packages + update bundle/
  fixtures + `update.pub`, generates dev Argon2id account records with
  `nexora-passwd` and `session.conf`, and builds the 64 MB ext4 desktop and
  shell-session root images checked with `e2fsck`.
- `scripts/build-kernel.sh` - resolves/uses the tracked config, embeds the
  initramfs, checks required options, builds `bzImage`, copies artifacts to
  `build/kernel/`.
- `scripts/build-iso.sh` - signs the kernel EFI image and builds both ISOs.
- `scripts/run-qemu.sh` - interactive Secure Boot QEMU boot with a persistent
  runtime rootfs copy in the cache (`NEXORA_FRESH=1` resets it).
- `scripts/clean.sh` - removes `build/`; `--all` also removes the WSL cache
  (source, kernel objects, keys, runtime rootfs).
- `tests/package_test.py` (`make test-package`) - builds the signed
  `nexora-hello-1.0.nxp` twice in isolated dirs, checks byte-identical output
  and manifest, verifies the Ed25519 signature with the dev public key,
  validates the `NXPKG2` header/sorted entries/BLAKE2b-256 digest, and
  confirms signature and payload tampering are detected.
- `tests/update_test.py` (`make test-update`) - builds app packages, hello 1.1
  and the signed `NXUPD1` bundle twice, checks deterministic rebuilds and
  tracked artifacts, verifies bundle and embedded package signatures/digests
  and file names, and rejects tampered bundle/package/wrong key.
- `tests/qemu_boot_test.py` - Secure Boot signed boot 1 + screenshot, signed
  boot 2 (same rootfs copy) for boot-count persistence, unsigned negative
  test under Secure Boot; writes `m2-*` evidence and JSON.
- `tests/qemu_userland_test.py` (`make test-userland`) - boots the signed ISO
  with Secure Boot OVMF and drives the serial console over a QEMU Unix
  socket: wrong/correct Argon2id logins (root and uid 1000), shell
  built-ins/external commands, signed package verify/install/list/idempotence
  and root-only install, unsandboxed and sandboxed probe (Landlock `EACCES`,
  seccomp socket `EPERM`), privilege separation, logout service restart;
  asserts passwords are absent from the transcript; writes `m3-*` evidence.
- `tests/qemu_m4_test.py` (`make test-m4`) - boots the signed ISO with Secure
  Boot OVMF and drives the serial console: signed package verification and
  tampered fixture rejection; installs hello 1.0 and welcome 1.0; runs
  `nexora-app run welcome` as root and uid 1000 (sandbox markers, state
  file); rejects tampered update bundle; applies `nexora-update-1.1.nxu`
  (hello + welcome 1.1), checks files/DB/state and app 1.1; rolls back and
  checks restored files/DB and removed 1.1 artifacts; verifies uid 1000 cannot
  apply/rollback; writes `m4-qemu-test.json`, `m4-userland-serial.log`,
  `m4-qemu.log`. Uses the `nexora-rootfs-shell.ext4` variant.
- `tests/qemu_m5_test.py` (`make test-m5`) - boots the default desktop rootfs
  under Secure Boot OVMF with VGA EDID 1280x720 and drives serial + QEMU
  monitor `screendump`: verifies splash, graphical login stages, wrong-password
  error frame, uid 1000 desktop login, five built-in app views, close, theme
  switch to violet, unknown command, quit/login restart; captures PNGs and
  checks dimensions/pixel stats/frame hashes/determinism/accent pixels, idle
  memory, render timings and ISO size; asserts passwords never appear in the
  transcript or evidence. Writes `m5-*` evidence.
- `tests/qemu_debug_test.py` - starts the signed ISO under Secure Boot OVMF
  paused with `-S` + gdbstub, drives GDB with `vmlinux`, hardware breakpoints
  on `start_kernel` and `kernel_init`, verifies hit addresses vs `System.map`.

## Build data flow

```
kernel.org tarball (SHA-256 verified in kernel/source.lock)
        |
        v  ~/.cache/nexora-os/build/src/linux-6.18.70
kernel build (O=~/.cache/nexora-os/build/kernel-out)
        ^
        |  embedded stage 1 initramfs cpio (12 KB)
init/nexora_init.c -> initramfs.cpio
        |
        v
build/kernel/{bzImage (3.8 MB), System.map, vmlinux, config, *.sha256}
        |
        |  sbsign with NEXORA dev db key -> signed BOOTX64.EFI
        v
build/nexora.iso (signed, 101,042,176 bytes / 96 MiB) + build/nexora-unsigned.iso
  includes /nexora/rootfs.ext4
        ^
        |
rootfs/ overlay + system/desktop binaries + signed .nxp packages
  + signed .nxu update bundle + negative fixtures + update.pub + users.conf
  + session.conf (desktop|shell)
        -> build/nexora-rootfs.ext4 + build/nexora-rootfs-shell.ext4 (64 MB ext4)
        ^
        |
system/{manager,services,auth,shell,sandbox,pkg,apps,update,desktop}/*.c
  + system/include/{nexora_user.h,nexora_argon2.h,nexora_seccomp.h,
                    nexora_landlock.h,nexora_pkgfmt.h,nexora_gfx.h,
                    nexora_font5x7.h}
  + SDK tools/nexora-sdk + applications/welcome
  + pinned PHC Argon2 20190702 objects (Argon2id + BLAKE2b)
  + pinned TweetNaCl 20140427 object (Ed25519 verify)
        |
        v
QEMU + OVMF Secure Boot (PK/KEK/db enrolled in per-run vars)
  -> signed boot test, unsigned rejection test, GDB debug test,
     signed package/update host tests, M3 interactive test, M4 update/app test,
     M5 desktop software-render/screenshot test
```

The WSL build cache is kept outside the repository and outside `/mnt/c` to
avoid path-with-spaces problems in kernel build helpers and to keep builds
fast.

## Resource budgets

| Budget | Target | Phase 5 status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | 101,042,176 bytes (~101 MB / 96 MiB; `build/nexora.iso` includes 64 MB rootfs image) |
| Kernel bzImage | - | 3,814,400 bytes (3.6 MiB) |
| Root filesystem | - | 64 MB ext4 build image (minimal, mostly empty); desktop and shell-session variants |
| Minimum RAM | 2 GB (4 GB recommended) | Tests run with 2048 MB QEMU RAM |
| Idle RAM | <= 512 MB (full OS) | Phase 5 desktop under QEMU/OVMF TCG at 1280x720: `MemTotal` 2,009,152 kB, `MemAvailable` 1,960,376 kB, used 48,776 kB (~47.6 MiB) via `/proc/meminfo` at desktop ready |
| Storage | 16 GB min (32 GB recommended) full OS | Build rootfs image is 64 MB; installer/partition layout not built yet |
| Display | 1280x720 software rendering | Phase 5: 1280x720 logical canvas centered in fb mode, verified under QEMU VGA EDID 1280x720 with freestanding CPU renderer; max observed frame render 81 ms under TCG |
| CPU baseline | Dual-core x86_64 | QEMU tests use 2 vCPU |
| Security | signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed updates, default-deny network, no telemetry, no custom crypto | Signed boot + Secure Boot dev workflow + integrity lockdown; graphical Argon2id login with fd-3 handoff to uid 1000 desktop; Landlock+seccomp sandbox with per-app profiles; Ed25519-signed NXPKG2 packages; signed NXUPD1 atomic update/rollback; inherited seccomp default-deny network; **FDE/LUKS2, installer, production key custody/A-B slots deferred**; no telemetry; no custom crypto |

These are product targets for the complete OS. Phases 1-5 verify image sizes,
early boot under Secure Boot, persistent rootfs/service supervision, Argon2id
login/privilege separation (text and graphical), sandbox policy with per-app
profiles, signed package/update verification and rollback, default-deny
network enforcement, and 1280x720 software-rendered splash/login/desktop with
idle-memory and frame-time measurements; FDE, installer, physical-hardware
validation and production key custody remain later work.

## Deferred / future components (not yet implemented)

| Directory | Planned responsibility |
| --- | --- |
| `boot/` | Structured UKI assembly, production key custody/enrollment, installer key enrollment, recovery/rollback boot policy |
| `system/` | Full-disk encryption (dm-crypt/LUKS2 + Argon2id), installer/partitioning, production credential enrollment, A/B system slots and boot-failure auto-revert, broader sandbox policy, keyboard/mouse/evdev input, GPU/DRM acceleration, external sandboxed GUI app runtime, network support only with default-deny policy |
| `desktop/` | Currently only a pointer; implemented Phase 5 sources live in `system/desktop/`. Future: physical-hardware UI validation, external GUI app integration |
| `applications/` | Additional NEXORA applications beyond the `welcome` sample and desktop built-in views; SDK expansion and richer sandbox profiles |
| `tools/` | Additional developer tooling, image builders and host utilities beyond the Phase 4 SDK |

## Hardware and driver support (Phase 5)

NEXORA OS is validated only on **QEMU/OVMF emulated x86_64 hardware**. It is
not yet laptop-ready and does not claim 100% compatibility with all laptop
brands or ports; per-model physical testing is required.

| Hardware / port | Phase 5 status | Kernel config / notes |
| --- | --- | --- |
| UEFI boot / Secure Boot | QEMU/OVMF only | Signed kernel EFI stub; development keys not enrolled on physical laptops |
| Root storage | `virtio-blk` (`/dev/vda`) only | `CONFIG_VIRTIO_BLK=y`; `CONFIG_ATA`, SATA/AHCI, `CONFIG_BLK_DEV_NVME`, `CONFIG_SCSI`, `CONFIG_MMC` not enabled |
| USB ports / USB boot | Not supported | `CONFIG_USB_SUPPORT` unset; no xHCI/EHCI/UHCI, USB HID or USB mass storage |
| Keyboard / touchpad / mouse | Not supported | `CONFIG_INPUT_EVDEV`, keyboard, mouse, touchscreen and `CONFIG_HID_SUPPORT` unset; serial console drives the UI |
| Display / GPU | Basic EFI framebuffer only | `CONFIG_FB_EFI=y` + fbdev software renderer; `CONFIG_DRM` unset (no GPU, backlight or rotation drivers) |
| ACPI / power / thermal | Minimal ACPI core only | Battery, AC, power button, thermal and watchdog unset |
| Audio | Not supported | `CONFIG_SOUND`/`CONFIG_SND` unset |
| Network / Wi-Fi / Bluetooth | Disabled by design | `CONFIG_NETDEVICES`/WLAN/NIC drivers unset; default-deny network policy |
| Loadable kernel modules | Not supported | `CONFIG_MODULES` unset; current image has no module loading surface |
| Installer / partitioning | Not implemented | 64 MB ext4 image embedded in ISO; no real-disk layout or USB installer |

Installer/first-boot sign-in and hardware enablement (USB, storage, input,
ACPI, display/GPU, optional audio and Wi-Fi/Bluetooth with firmware licensing
review, module strategy, real-disk/USB installer, Secure Boot production
enrollment and per-model physical validation) are planned in
[roadmap.md](roadmap.md):
- **Phase 6A** — installer program in the ISO, GPT ESP + ext4 layout, copy
  signed kernel/rootfs to disk, UEFI boot entry, install-time username/Argon2id
  account setup, reboot from installed disk to splash → graphical login →
  desktop, automated QEMU install-boot-sign-in test.
- **Phase 6B** — physical hardware drivers, physical USB installer and a named
  reference-laptop acceptance gate, followed by per-model physical validation.
- **Phase 7** — applications and browser ecosystem: **Brave** is the planned
  target browser (not installed) and would be the first large third-party
  Chromium-based component; it needs a runtime/porting architecture for the
  freestanding userland, signed packaging/updates, a Landlock/seccomp sandbox
  profile, explicit per-app network policy preserving default-deny, input/
  audio/rendering prerequisites, telemetry-off defaults and complete
  provenance/license review. No browser is present in the Phase 5 image.
- **Phase 8** — Settings, Appearance and desktop completeness: functional
  Settings hub, Appearance (light/dark, accents, wallpapers, fonts, icons,
  panel/dock layout, animations, high contrast), launcher/quick settings/
  notifications/workspaces/window management/lock screen, accounts/session,
  input/display/sound/power/date-locale settings, accessibility,
  everyday system apps and a graphical update/recovery center. The Phase 5
  Settings view is read-only and only the teal/violet theme toggle exists.
- **Phase 9** — Wi-Fi, Bluetooth and networking: upstream Wi-Fi/Bluetooth/
  Ethernet drivers and firmware with provenance/license review, a NEXORA
  network manager (DHCP/DNS/WPA2/WPA3 via upstream audited code, no custom
  crypto), Wi-Fi and Bluetooth settings/UI, airplane mode, firewall and
  per-app network permissions while preserving default-deny networking and no
  telemetry. No Wi-Fi/Bluetooth hardware, stack or settings UI exists in
  Phase 5.

Neither the physical install/sign-in flow nor Brave/Settings/Appearance/Wi-Fi/
Bluetooth integration is implemented or claimed yet. Adding drivers or
connectivity must preserve the existing default-deny network and
freestanding-userspace conventions, and Secure Boot key enrollment must move
beyond development keys.

## Known limitations of Phase 5

- **Not laptop-compatible yet:** no installer/first-boot sign-in flow on real
  disks (Phase 6A), and no USB, SATA/AHCI, NVMe, MMC, GPU/DRM,
  keyboard/touchpad/evdev, ACPI battery/power, audio or Wi-Fi drivers (Phase
  6B) are enabled; USB ports do not work. Physical-hardware compatibility
  cannot be guaranteed across all brands without per-model testing; see
  [roadmap.md](roadmap.md) Phase 6A/6B.
- **No browser or third-party desktop software:** Brave is the planned target
  browser (roadmap Phase 7, not started), but is not installed, packaged or
  verified. The Phase 5 image has no libc/dynamic loader, network stack,
  audio, keyboard/mouse input or GPU/DRM driver, so browser integration needs
  an approved runtime/sandbox/signing architecture, provenance/license review
  and budget validation first.
- **Settings and Appearance are not functional yet:** the Settings view is a
  read-only status panel and only the serial `t` teal/violet theme toggle
  exists. There is no persistent Settings hub, light/dark mode, wallpaper/
  font/icon/panel customization, window management, launcher, notification
  center, workspaces, account management UI, accessibility controls or real
  everyday apps; all are planned for roadmap Phase 8.
- **No Wi-Fi, Bluetooth or desktop networking:** there is no wireless/Ethernet
  driver/firmware, WPA2/WPA3 supplicant, network manager/DHCP/DNS, firewall/
  per-app network UI, airplane mode, Wi-Fi scan/connect or Bluetooth pairing/
  device settings. The image boots with `-nic none` and default-deny network;
  roadmap Phase 9 plans connectivity while keeping default-deny and no
  telemetry. No Wi-Fi/Bluetooth support is claimed.
- Desktop UI exists for QEMU/OVMF at 1280x720 with a freestanding CPU software
  renderer; there is no GPU acceleration, no physical-hardware validation and
  no keyboard/mouse/evdev input stack. Interaction is line-oriented over the
  serial console, so the desktop and app views are driven by text commands in
  tests rather than pointer/keyboard events.
- The five built-in desktop apps (Welcome, Files, Terminal, Settings, About)
  are compiled-in compositor views, not externally loaded GUI applications
  under `nexora-app` Landlock/seccomp profiles. Settings is a read-only status
  view in Phase 5 (functional Settings/Appearance planned for Phase 8). Signed
  app runtime usage remains text-mode (`nexora-app run welcome`).
- The boot splash intentionally holds 2500 ms before login (QEMU TCG test
  measured desktop ready 11.07 s after boot start); this is a design choice
  for a visible splash, not a boot-time optimization guarantee.
- UEFI x86_64 only; validated only with QEMU/OVMF on the development machine,
  not physical hardware.
- Secure Boot uses **development keys** in the WSL cache and a per-run OVMF
  variable store; there is no production key custody, no MOK/Microsoft UEFI
  CA enrollment workflow, no installer key enrollment and no dbx lifecycle.
- The Ed25519 update signing key is also a **development key** in the WSL
  cache (`update-keys/update.key`, 0600); the matching public key is staged at
  `/etc/nexora/update.pub`. There is no production key custody, rotation,
  revocation, anti-rollback freshness or network update channel.
- **FDE (dm-crypt/LUKS2 + Argon2id) is not implemented**: root filesystem is
  unencrypted ext4. Deferred because the verification host lacks `cryptsetup`
  tooling and apt access was blocked, and the kernel config does not enable
  dm-crypt/LUKS2; it is not claimed as done.
- No installer or partition layout: the rootfs is a 64 MB ext4 image carried
  in the ISO and attached as a virtio-blk disk in QEMU. Real single-disk USB
  boot, install-time credential/key enrollment and recovery are later work.
- Development credentials (`root`/`nexora-dev`, `nexora`/`nexora-user`) and
  fixed Argon2id salts are in the image for verification only; they are
  public and must not be used in production.
- Update transactions are explicit signed apply/rollback over the single
  persistent rootfs, not an A/B image switch: no boot-failure auto rollback,
  no separate recovery slot, no power-loss-tested transaction guarantee.
  Package install (`nexora-pkg install`) is per-file atomic but not a full
  multi-file transaction; `nexora-update` is the transactional path.
- Sandbox is Landlock + seccomp confinement with per-app profiles; there is no
  IPC broker, resource limiting, multi-process policy or GUI integration.
  The default-deny network filter denies socket/io_uring syscalls;
  `CONFIG_NET`/`CONFIG_INET` exist only as build dependencies and no NIC
  drivers/protocol families are exposed.
- Signed boot image is a signed kernel EFI stub with embedded initramfs and
  fixed built-in command line, not a full PE/COFF UKI with separate
  cmdline/initrd/signature sections.
- Always-on integrity lockdown is forced by kernel config
  (`CONFIG_LOCK_DOWN_KERNEL_FORCE_INTEGRITY=y`) rather than toggled by a
  Secure Boot policy at runtime; Secure Boot state is reported separately.
- No KASLR in this config so GDB debug breakpoints are deterministic.
- Kernel has no general storage drivers beyond virtio-blk/ext4; QEMU tests use
  `-nic none`. The kernel still embeds a build timestamp, so
  `make kernel`/`make iso` produce different image hashes between rebuilds
  (only `.nxp`/`.nxu` artifacts are bit-for-bit reproducible for a given dev key).
- The rootfs image is small and fixed-size (64 MB); growing it or using other
  block devices requires installer work.
- WSL2 Ubuntu is build/test tooling only. No Ubuntu userland, packages or
  rootfs files are placed in the ISO or root filesystem image.

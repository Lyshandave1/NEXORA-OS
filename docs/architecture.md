# NEXORA OS architecture (Phase 3)

NEXORA OS is an independent Linux distribution assembled from an unmodified,
pinned upstream Linux kernel and NEXORA-owned userspace and system software.
"Independent" means the OS does not derive from Ubuntu, Debian, Fedora, Arch
or any other existing distribution: no distribution rootfs, package set,
init system or userspace source is used or shipped. Upstream Linux and the
pinned PHC Argon2 reference library (`CC0-1.0 OR Apache-2.0`, linked into
NEXORA auth/package binaries) are the only third-party runtime components,
alongside NEXORA-owned files built in this repository.

## Design principles

- **Upstream Linux, pinned.** NEXORA uses a released kernel.org Linux kernel
  and tracks its resolved configuration in Git.
- **Own userspace.** The stage 1 initramfs `/init`, the system manager
  (PID 1 after switch-root), all services and Phase 3 userland (login, shell,
  sandbox, package manager, passwd helper) are NEXORA source, freestanding,
  using raw Linux x86_64 system calls and no C library.
- **Lightweight first.** Target machines include dual-core x86-64 systems with
  2 GB RAM minimum (4 GB recommended), 16 GB storage minimum (32 GB
  recommended), and 1280x720 displays with software rendering.
- **Security is a hard requirement.** The product requirements are signed
  boot/UKI, Secure Boot support, full-disk encryption (dm-crypt/LUKS2 with
  Argon2id), Argon2id authentication, application sandboxing, signed atomic
  updates, default-deny networking, no telemetry, and no custom cryptography.
  Phase 2/3 implement a signed Secure Boot path, always-on integrity lockdown,
  Argon2id authentication/login, a Landlock+seccomp sandbox foundation and a
  PID-1-inherited default-deny network policy; FDE, installer and signed
  atomic updates remain future work. See [security.md](security.md).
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
NEXORA login               (planned for Phase 5 / auth phase)
        |
        v
NEXORA desktop + apps      (planned for later phases)
```

The first screen on real hardware is the OEM UEFI firmware logo. It is drawn
by the firmware and is **not controlled by NEXORA OS**.

Phase 3 keeps the same text-mode Secure Boot path underneath that future
experience and adds Argon2id login, shell, sandbox and package policy:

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
Text banner, oneshot boot-report, daemons heartbeat + restart-probe + login
        |
        v
NEXORA SYSTEM READY on framebuffer /dev/tty0 and serial /dev/ttyS0
        |
        v
PID 1 supervision loop (wait4 reaping + daemon restart)
        |
        v
nexora-login (Argon2id) -> drop gid/uid -> nexora-sh -> nexora-pkg / nexora-sandbox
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
  - `/usr/bin/nexora-pkg` - `.nxp` verify/install/list package manager;
  - `/usr/libexec/nexora-boot-report` - oneshot boot report;
  - `/usr/libexec/nexora-heartbeat` - heartbeat daemon;
  - `/usr/libexec/nexora-restart-probe` - supervision restart probe daemon;
- staged `.nxp` demo package under `/var/lib/nexora/packages/`;
- empty directories `/dev`, `/proc`, `/sys`, `/run`, `/tmp` (1777),
  `/root` (0700), `/home/nexora` (1000:1000, 0755), `/var/lib/nexora`,
  `/var/log`.

Ownership is normalized to root:root (except `/home/nexora` 1000:1000) inside
a `fakeroot` session; `mke2fs` populates the image from the staged directory;
`e2fsck -fn` must report the image clean. No host libc, distribution packages
or host `/usr` files are copied. The image is attached as a writable
virtio-blk disk in QEMU; the build artifact itself is never modified by tests
(tests use a temp copy).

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
- **Package format and manager (`scripts/build-packages.py`,
  `system/pkg/nexora_pkg.c`, `/usr/bin/nexora-pkg`).** Deterministic
  `NXPKG1` format: 60-byte big-endian header (magic, name/version/arch
  lengths, reserved=0, file count, payload length, BLAKE2b-256 payload
  digest), names, then sorted entries `(path_len, mode, data_len, path, data)`.
  Builder sorts entries and emits no timestamps/owner metadata; two builds are
  byte-identical. `nexora-pkg verify` validates bounds and the digest using
  upstream BLAKE2b from the pinned Argon2 tree; `install` (euid 0 only) checks
  safe paths under `/usr/` or `/etc/nexora/`, creates directories, writes
  atomically with requested modes, updates `/var/lib/nexora/packages.db`
  idempotently; `list` prints the DB. Demo package:
  `/var/lib/nexora/packages/nexora-hello-1.0.nxp` (221 bytes).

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
- `scripts/build-system.sh` - compiles/audits the manager, services, Argon2id
  passwd/login, shell, sandbox, probe and package manager.
- `scripts/build-packages.py`, `scripts/build-packages.sh` - deterministic
  `.nxp` package builder + manifest (`build/packages/`).
- `scripts/build-rootfs.sh` - runs the package build, stages overlay + binaries
  + packages, generates dev Argon2id account records with `nexora-passwd`, and
  builds the 64 MB ext4 root image checked with `e2fsck`.
- `scripts/build-kernel.sh` - resolves/uses the tracked config, embeds the
  initramfs, checks required options, builds `bzImage`, copies artifacts to
  `build/kernel/`.
- `scripts/build-iso.sh` - signs the kernel EFI image and builds both ISOs.
- `scripts/run-qemu.sh` - interactive Secure Boot QEMU boot with a persistent
  runtime rootfs copy in the cache (`NEXORA_FRESH=1` resets it).
- `scripts/clean.sh` - removes `build/`; `--all` also removes the WSL cache
  (source, kernel objects, keys, runtime rootfs).
- `tests/package_test.py` (`make test` first, `make test-package`) - builds
  the demo `.nxp` twice in isolated dirs, checks byte-identical output and
  manifest, verifies against `build/packages`, validates the BLAKE2b-256
  digest and sorted entries, and confirms a flipped payload byte is detected.
- `tests/qemu_boot_test.py` - Secure Boot signed boot 1 + screenshot, signed
  boot 2 (same rootfs copy) for boot-count persistence, unsigned negative
  test under Secure Boot; writes `m2-*` evidence and JSON.
- `tests/qemu_userland_test.py` (`make test`, `make test-userland`) - boots
  the signed ISO with Secure Boot OVMF and drives the serial console over a
  QEMU Unix socket: wrong/correct Argon2id logins (root and uid 1000), shell
  built-ins/external commands, package verify/install/list/idempotence and
  root-only install, unsandboxed and sandboxed probe (Landlock `EACCES`,
  seccomp socket `EPERM`), privilege separation, logout service restart;
  asserts passwords are absent from the transcript; writes `m3-*` evidence.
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
build/kernel/{bzImage (3 MB), System.map, vmlinux, config, *.sha256}
        |
        |  sbsign with NEXORA dev db key -> signed BOOTX64.EFI
        v
build/nexora.iso (signed, 101 MB / 96 MiB) + build/nexora-unsigned.iso
  includes /nexora/rootfs.ext4
        ^
        |
rootfs/ overlay + system binaries + .nxp packages + generated users.conf
        -> build/nexora-rootfs.ext4 (64 MB ext4)
        ^
        |
system/{manager,services,auth,shell,sandbox,pkg}/*.c
  + system/include/{nexora_user.h,nexora_argon2.h,nexora_seccomp.h}
  + pinned PHC Argon2 20190702 objects (Argon2id + BLAKE2b)
        |
        v
QEMU + OVMF Secure Boot (PK/KEK/db enrolled in per-run vars)
  -> signed boot test, unsigned rejection test, GDB debug test,
     package reproducibility test, interactive M3 userland test
```

The WSL build cache is kept outside the repository and outside `/mnt/c` to
avoid path-with-spaces problems in kernel build helpers and to keep builds
fast.

## Resource budgets

| Budget | Target | Phase 3 status |
| --- | --- | --- |
| Base ISO size | <= 2 GB | 101 MB / 96 MiB (`build/nexora.iso` includes 64 MB rootfs image) |
| Kernel bzImage | - | 3.8 MB (3.6 MiB) |
| Root filesystem | - | 64 MB ext4 build image (minimal, mostly empty) |
| Minimum RAM | 2 GB (4 GB recommended) | Tests run with 2048 MB QEMU RAM |
| Idle RAM | <= 512 MB (full OS) | Not measured with desktop; PID 1 + three tiny daemons + login/shell, all freestanding |
| Storage | 16 GB min (32 GB recommended) full OS | Build rootfs image is 64 MB; installer/partition layout not built yet |
| Display | 1280x720 software rendering | 1280x800 text framebuffer verified under QEMU stdvga + OVMF |
| CPU baseline | Dual-core x86_64 | QEMU tests use 2 vCPU |
| Security | signed boot, Secure Boot, FDE, Argon2id auth, sandboxing, signed updates, default-deny network, no telemetry, no custom crypto | Signed boot + Secure Boot dev workflow + integrity lockdown; Argon2id auth/login, Landlock+seccomp sandbox foundation, `.nxp` package integrity (unsigned), inherited seccomp default-deny network implemented; FDE/LUKS2 + installer and signed updates deferred; no telemetry; no custom crypto |

These are product targets for the complete OS. Phase 3 verifies image sizes,
early boot under Secure Boot, persistent rootfs/service supervision, Argon2id
login/privilege separation, sandbox policy, package reproducibility and
default-deny network enforcement; full-system memory/storage budgets, FDE,
installer and desktop rendering are later phases.

## Deferred / future components (not yet implemented)

| Directory | Planned responsibility |
| --- | --- |
| `boot/` | Structured UKI assembly, production key custody/enrollment, installer key enrollment, recovery/rollback boot policy |
| `system/` | Full-disk encryption (dm-crypt/LUKS2 + Argon2id), installer/partitioning, signed atomic updates, production credential enrollment, broader sandbox policy, network support only with default-deny policy |
| `desktop/` | Compositor, shell, graphical boot splash and login UI (planned for Phase 5) |
| `applications/` | NEXORA applications, SDK and sandbox profiles |
| `tools/` | Developer tooling, image builders and host utilities |

## Known limitations of Phase 3

- Text-mode bring-up only; no graphical splash, desktop or apps.
- UEFI x86_64 only; validated only with QEMU/OVMF on the development machine,
  not physical hardware.
- Secure Boot uses **development keys** in the WSL cache and a per-run OVMF
  variable store; there is no production key custody, no MOK/Microsoft UEFI
  CA enrollment workflow, no installer key enrollment and no dbx lifecycle.
- **FDE (dm-crypt/LUKS2 + Argon2id) is not implemented**: root filesystem is
  unencrypted ext4. Deferred because the verification host lacks `cryptsetup`
  tooling and apt access was blocked; it is not claimed as done.
- No installer or partition layout: the rootfs is a 64 MB ext4 image carried
  in the ISO and attached as a virtio-blk disk in QEMU. Real single-disk USB
  boot, install-time credential/key enrollment and recovery are later work.
- Development credentials (`root`/`nexora-dev`, `nexora`/`nexora-user`) and
  fixed Argon2id salts are in the image for verification only; they are
  public and must not be used in production.
- `.nxp` packages are unsigned (BLAKE2b-256 integrity digest only); signed
  atomic updates are Phase 4.
- Sandbox is a Landlock + seccomp policy foundation (no IPC broker, resource
  limits or per-app profiles yet). The default-deny network filter denies
  socket/io_uring syscalls; `CONFIG_NET`/`CONFIG_INET` exist only as build
  dependencies and no NIC drivers/protocol families are exposed.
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
  (only `.nxp` packages are bit-for-bit reproducible).
- The rootfs image is small and fixed-size (64 MB); growing it or using other
  block devices requires installer work.
- WSL2 Ubuntu is build/test tooling only. No Ubuntu userland, packages or
  rootfs files are placed in the ISO or root filesystem image.

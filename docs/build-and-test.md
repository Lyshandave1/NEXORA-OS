# Building and testing MAWAX OS (Phases 1–6A + 6B/7/8/10 QEMU baselines)

> **New test targets (2026-12-29):**
> - `make test-interaction` (`tests/qemu_interaction_test.py`): boots the
>   signed ISO with USB keyboard + USB tablet and drives real Linux evdev
>   input through QMP `input-send-event`: pointer calibration, dock clicks,
>   typed Settings search/Backspace/Enter, slider click + drag, Control Center,
>   window drag/resize, Files wheel + scrolled-row click, context menu,
>   menu-bar dropdown, Calculator keypad, lock screen typing, Super shortcuts,
>   Spotlight, editor typing/save, and ext4 persistence via `e2fsck`/`debugfs`
>   (50 checks, PASS 43.8 s).
> - `make test-lowend` (`tests/qemu_lowend_test.py`): 512 MB RAM / 1 vCPU /
>   no-GPU low-end verification.
> - Kernel fragment now enables VMware guest drivers (`vmwgfx` fbdev, PVSCSI +
>   Fusion MPT storage, `e1000`/`vmxnet3`, USB xHCI/EHCI HID), plus required
>   parent options (`HYPERVISOR_GUEST`, `HID_SUPPORT`, `SCSI_LOWLEVEL`).
>   Regenerate `kernel/config/mawax-x86_64.config` after fragment edits with
>   `MAWAX_KERNEL_CONFIG_INPUT=/nonexistent/mawax.config MAWAX_WRITE_CONFIG=1 bash scripts/build-kernel.sh`.

> **Test targets added 2026-12-25:**
> - `make test-m6a` (`tests/qemu_m6a_test.py`): Secure Boot QEMU live ISO
>   install to blank 256 MiB GPT disk (`mawax-install`) → detach ISO → UEFI
>   boot from installed `/dev/vda2` → old dev credentials rejected → enrolled
>   Argon2id sign-in → 1280x720 desktop → reboot persistence (`boot-count=2`).
> - `make test-m6b-m10` (`tests/qemu_m6b_m10_test.py`): Secure Boot QEMU
>   verification of Phase 6B hardware (NVMe, USB xHCI + HID `evdev`, RTC,
>   `pstore`, local-only `/var/log/mawax-boot.log`, `-vga none` headless
>   fallback), Phase 7 (`mawax-net` Ethernet discovery, airplane mode,
>   per-app policy, Root CA anchor, default-deny `EPERM`), Phase 8 (macOS-
>   inspired double-buffered UI, persistent Settings Hub, Light/Dark, accents,
>   wallpapers, High Contrast, Reduced Motion, live Files, Calculator, Lock
>   Screen, reboot persistence + reset), and Phase 10 (`mawax-update`
>   anti-rollback replay rejection).
> - `MAWAX_RELEASE=1 make kernel`: optional Phase 10 release build with
>   KASLR (`CONFIG_RANDOMIZE_BASE=y`); default builds keep KASLR off for
>   deterministic `make debug` GDB breakpoints and set deterministic
>   `KBUILD_BUILD_TIMESTAMP`.
> - `make test` runs all tests end-to-end (`package`, `update`, M2, M3, M4,
>   M5, M6A, M6B–M10, interaction, low-end).

All build and test commands are designed for an Ubuntu 24.04 WSL2 distribution on
Windows. The repository can live on the Windows drive (paths with spaces are
supported); kernel source, Argon2/TweetNaCl source/objects, objects and
development keys are cached inside the WSL ext4 filesystem at
`~/.cache/mawax-os/build`.

The WSL distribution is build/test tooling only. Nothing from the Ubuntu
rootfs is copied into the ISO or root filesystem image; the images contain
only the pinned upstream Linux kernel, its embedded MAWAX stage 1 initramfs,
the compiled MAWAX system/userland/desktop binaries + rootfs overlay + signed
`.nxp` packages + signed update bundle + update public key, the pinned PHC
Argon2 reference objects linked into MAWAX binaries, the pinned TweetNaCl
object linked into package/update tools, and generated boot/root structures.

## 1. One-time environment setup

From a WSL Ubuntu 24.04 shell:

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/MAWAX OS"
sudo bash scripts/setup-wsl.sh
make doctor
```

`setup-wsl.sh` installs host tools via apt: `build-essential`, `gcc`, `ld`,
`make`, `bison`, `flex`, `bc`, `libelf-dev`, `libssl-dev`, `libncurses-dev`,
`cpio`, `gzip`, `xz-utils`, `tar`, `curl`, `git`, `python3`, `gdb`,
`dosfstools`, `mtools`, `e2fsprogs`, `fakeroot`, `openssl`, `sbsigntool`,
`python3-virt-firmware`, `xorriso`, `ovmf`, `qemu-system-x86`,
`qemu-system-gui`, `qemu-utils`, `ca-certificates`.

`make doctor` checks every required command, locates both normal and Secure
Boot OVMF firmware, prints the cache/output/key locations, and reports
whether `/dev/kvm` is accessible.

Expected tail of `make doctor`:

```
Environment summary:
  kernel : Linux 6.18.58.1-microsoft-standard-WSL2 x86_64 GNU/Linux
  distro : ubuntu 24.04
  CPUs   : 8
  cache  : /home/<user>/.cache/mawax-os/build
  output : /mnt/c/.../MAWAX OS/build
  keys   : /home/<user>/.cache/mawax-os/build/secureboot-keys
  update keys : /home/<user>/.cache/mawax-os/build/update-keys
  KVM    : not available (QEMU will use TCG software emulation)  # or available

Phase 5 build environment: OK
```

### KVM (optional)

If `/dev/kvm` exists but your user is not in the `kvm` group, QEMU falls back
to TCG software emulation. The tests pass either way (about 21-34 s for the
Secure Boot boot test, 9-12 s for M3, 8-10 s for M4, 16 s for the M5 desktop
test and 4-7 s for the debug test in TCG on the verification machine). To try
KVM:

```bash
sudo usermod -aG kvm "$USER"
# from Windows:
wsl --terminate Ubuntu-24.04
# reopen the distro and rerun `make doctor`
```

## 2. Build

The steps can be run individually or through dependencies (`make iso`,
`make test`, `make debug`).

### 2.1 Kernel

```bash
make kernel
```

`scripts/build-kernel.sh` performs:

1. `scripts/fetch-kernel.sh` - downloads
   `https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.70.tar.xz`
   (~148 MB) if not cached, verifies its SHA-256 against
   `kernel/source.lock`, and extracts it to
   `~/.cache/mawax-os/build/src/linux-6.18.70`.
2. `scripts/build-init.sh` - compiles `init/mawax_init.c` with GCC
   (`-ffreestanding -nostdlib -static -fno-pie -mno-red-zone ...`), audits the
   ELF for undefined symbols and dynamic loader, stages
   `/init`, `/dev`, `/proc`, `/sys`, `/tmp`, `/newroot`, and writes a
   deterministic newc `initramfs.cpio` (~12 KB).
3. Applies the tracked config `kernel/config/mawax-x86_64.config` (or derives
   one from `mawax-x86_64.fragment` if the tracked file is absent), sets
   `CONFIG_INITRAMFS_SOURCE` to the cache cpio path, runs `olddefconfig`,
   checks required options, builds `bzImage`, and copies artifacts to
   `build/kernel/`:
   - `bzImage` (~3.8 MB, 3.6 MiB) and `bzImage.sha256`
   - `System.map`
   - `vmlinux` (unstripped ELF for GDB)
   - `config` (normalized copy)

First full build: about three minutes on 8 cores. Incremental kernel rebuilds
after changing the stage 1 init or config: seconds (but still phony: each
`make kernel`/`make iso` rebuilds and changes the embedded build timestamp).

#### Updating the kernel configuration

- Edit the seed fragment: `kernel/config/mawax-x86_64.fragment`.
- Delete or move the tracked resolved config, then regenerate it:

```bash
mv kernel/config/mawax-x86_64.config /tmp/mawax-config.old
MAWAX_WRITE_CONFIG=1 make kernel
```

`scripts/build-kernel.sh` then runs `allnoconfig` with
`KCONFIG_ALLCONFIG=<fragment>`, `olddefconfig`, checks required options
(including `CONFIG_VIRTIO_BLK=y`, `CONFIG_EXT4_FS=y`, `CONFIG_EFIVAR_FS=y`,
`CONFIG_SECURITYFS=y`, `CONFIG_SECURITY_LOCKDOWN_LSM=y`,
`CONFIG_LOCK_DOWN_KERNEL_FORCE_INTEGRITY=y`, `CONFIG_MODULES=n`,
`CONFIG_DEVMEM=n`, `CONFIG_STACKPROTECTOR_STRONG=y`,
`CONFIG_HARDENED_USERCOPY=y`, `CONFIG_FORTIFY_SOURCE=y`,
`CONFIG_SECURITY=y`, `CONFIG_SECURITY_DMESG_RESTRICT=y`,
`CONFIG_SECURITY_YAMA=y`, `CONFIG_CPU_MITIGATIONS=y`,
`CONFIG_STRICT_KERNEL_RWX=y`, `CONFIG_SECCOMP=y`,
`CONFIG_SECCOMP_FILTER=y`, `CONFIG_SECURITY_LANDLOCK=y`, `CONFIG_NET=y`,
`CONFIG_INET=y`, `CONFIG_IPV6=n`, `CONFIG_MPTCP=n`, `CONFIG_UNIX=n`,
`CONFIG_PACKET=n`, `CONFIG_NETDEVICES=n`, `CONFIG_VIRTIO_NET=n`), builds, and
writes the normalized resolved config back to
`kernel/config/mawax-x86_64.config` with `CONFIG_INITRAMFS_SOURCE=""`.

Note on networking: Linux 6.18's `SECCOMP_FILTER` depends on `NET`, and the
IPv4 core is a link dependency of the network core, so `CONFIG_NET`/`CONFIG_INET`
must be enabled for seccomp-BPF. This does not expose a usable network stack
(no IPv6/UNIX/PACKET protocol families, no network device drivers, no
`VIRTIO_NET`, QEMU `-nic none`), and PID 1 installs an inherited seccomp filter
denying all socket/io_uring syscalls before spawning services.

If an option is silently dropped due to a missing dependency, the build stops
with `ERROR: required kernel option CONFIG_... was not applied` - fix the
fragment rather than ignoring it.

Note: when the tracked config exists, the build always uses it; the fragment
is only a seed for regeneration. Keep both in sync by regenerating from the
fragment as above.

### 2.2 Secure Boot and update development keys

```bash
make keys
```

Generates (once) PK, KEK and db RSA-3072/SHA-256 X.509 certificates in
`~/.cache/mawax-os/build/secureboot-keys/` using `openssl`. Keys are 0600;
certificates are 0644. They are never committed to Git or copied into the ISO.
`scripts/build-iso.sh` calls `ensure_secureboot_keys` automatically. These
are **development keys**; production custody/enrollment is a later milestone.
To regenerate keys, remove the key directory (or `scripts/clean.sh --all`)
and rebuild the ISO.

`scripts/build-update-keys.sh` (invoked by `ensure_update_keys` in
`scripts/lib.sh` during rootfs/ISO builds) generates a development Ed25519
signing key once via `openssl genpkey -algorithm ED25519` in
`~/.cache/mawax-os/build/update-keys/update.key` (mode 0600) and writes the
raw 32-byte public key hex to `update.pub` (staged as
`/etc/mawax/update.pub`). The private key is never committed or copied into
the ISO; host signing uses OpenSSL 3 deterministic Ed25519 and guest
verification uses pinned TweetNaCl `crypto_sign_open`.

### 2.3 System binaries, packages, apps, updates and persistent root filesystem

```bash
make system      # builds Argon2+TweetNaCl objects + all freestanding binaries
make packages    # builds signed .nxp demo package (also run by rootfs)
make apps        # builds SDK sample app packages (welcome 1.0 and 1.1)
make updates     # builds signed NXUPD1 update bundle + tampered fixtures
make rootfs
```

`scripts/build-system.sh` first runs `scripts/build-argon2.sh` (pinned PHC
Argon2 `20190702` -> `argon2.o`, `core.o`, `ref.o`, `blake2b.o` in the WSL
cache) and `scripts/build-tweetnacl.sh` (pinned TweetNaCl `20140427` ->
`tweetnacl.o`, public domain), then compiles fourteen freestanding ELF64
binaries with no libc (audited for no dynamic loader / no undefined symbols):

- `mawax-init` (~11 KB) - system manager PID 1 after switch-root
- `mawax-boot-report` (~10 KB) - oneshot boot report
- `mawax-splash` (~10.5 KB) - Phase 5 oneshot graphical boot splash
- `mawax-heartbeat` (~9 KB) - heartbeat daemon
- `mawax-restart-probe` (~9 KB) - daemon restart probe
- `mawax-passwd` (~25 KB) - Argon2id PHC hash/verify helper
- `mawax-login` (~30 KB) - Argon2id login daemon (`/sbin/mawax-login`) with
  Phase 5 graphical login screen
- `mawax-sh` (~10 KB) - base CLI/interactive shell
- `mawax-sandbox` (~10 KB) - Landlock + seccomp launcher
- `mawax-probe` (~9 KB) - sandbox/network probe used by tests
- `mawax-pkg` (~23 KB) - signed `NXPKG2` verify/install/list package manager
- `mawax-app` (~10 KB) - per-app profile sandbox runtime
- `mawax-update` (~28 KB) - signed `NXUPD1` atomic update/rollback tool
- `mawax-desktop` (~21.5 KB) - Phase 5 desktop shell/software compositor

`scripts/build-packages.sh` runs `scripts/build-packages.py`, producing
`build/packages/mawax-hello-1.0.nxp` (285 bytes, signed `NXPKG2`, BLAKE2b-256
payload digest `5362e991aaeface60c861641a42f4f33a6d3b5b2a3fb1d23de5eb2b72a3a261b`),
`build/updates/mawax-hello-1.1.nxp` and `manifest.json`.

`scripts/build-apps.sh` runs the SDK (`tools/mawax-sdk/build_app.py`) for
`applications/welcome/app.json` (1.0 -> `build/apps/mawax-app-welcome-1.0.nxp`,
10028 bytes) and `app-1.1.json` (1.1 -> staged package used by the update
bundle). Each app package embeds the freestanding binary
`/usr/libexec/mawax-apps/welcome`, the root-owned profile
`/etc/mawax/apps/welcome.conf` and `/usr/share/mawax/apps/welcome/message.txt`.

`scripts/build-updates.sh` runs `scripts/build-updates.py`, producing the
signed update bundle `build/updates/mawax-update-1.1.nxu` (10589 bytes,
version 1.1, containing signed `mawax-app-welcome-1.1.nxp` and
`mawax-hello-1.1.nxp`), plus byte-tampered negative fixtures
`mawax-update-1.1-tampered.nxu` and `mawax-hello-1.0-tampered.nxp`.

`scripts/build-rootfs.sh` stages `rootfs/` (including `users.conf` generated at
build time with `mawax-passwd` Argon2id hashes, probe fixtures and the app
profile directory), all binaries (`mawax-app`, `mawax-update`,
`mawax-splash`, `mawax-desktop`), signed packages under
`/var/lib/mawax/packages/` (`mawax-hello-1.0.nxp`,
`mawax-app-welcome-1.0.nxp`), the signed update bundle and negative fixtures
under `/var/lib/mawax/updates/`, and `update.pub` as
`/etc/mawax/update.pub`. It normalizes ownership inside `fakeroot`
(root:root except `/home/mawax` 1000:1000; `/root` 0700,
`/etc/mawax/users.conf` 0600, `/tmp` 1777), creates the default
`build/mawax-rootfs.ext4` with `/etc/mawax/session.conf` = `desktop`
(64 MB, ext4, label `MAWAX_ROOT`, fixed UUID), verifies it with
`e2fsck -fn`, and writes `mawax-rootfs.ext4.sha256`. It then creates the
variant `build/mawax-rootfs-shell.ext4` with `session.conf` = `shell` for the
text-mode regression/debug tests. Neither root image contains host libraries,
Ubuntu userland or distribution packages. The signed ISO embeds the default
desktop root image as `/mawax/rootfs.ext4`.

### 2.3a Development accounts and keys (verification only)

`users.conf` format is `<name>:<uid>:<gid>:<home>:<PHC Argon2id string>`.
The image contains two **development** accounts with fixed salts and
`m=16384,t=2,p=1`:

| User | Password | uid/gid | Home |
| --- | --- | --- | --- |
| `root` | `mawax-dev` | 0 / 0 | `/root` |
| `mawax` | `mawax-user` | 1000 / 1000 | `/home/mawax` |

These credentials and the development update signing key are public/local-only
fixtures in the repository/build output/cache and must not be used outside QEMU
verification; the deferred installer is intended to enroll unique credentials
and production key custody.

### 2.4 ISO

```bash
make iso
```

This requires the kernel, rootfs and keys and produces:

- `build/mawax.iso` (101,042,176 bytes, ~101 MB / 96 MiB) + `.sha256` - Secure
  Boot signed image
  - internal 32 MB FAT16 EFI image `boot/efi.img` carrying
    `EFI/BOOT/BOOTX64.EFI` = the Linux kernel EFI stub signed with the MAWAX
    development `db` key (`sbsign`, verified with `sbverify`);
  - `/mawax/rootfs.ext4` - persistent root filesystem image;
  - `/MAWAX.txt` - image notes;
  - El Torito no-emulation boot, hybrid GPT, volume ID `MAWAX_OS`.
- `build/mawax-unsigned.iso` (same size) + `.sha256` - same layout with the
  unsigned kernel EFI stub, volume ID `MAWAX_OS_UNSIGNED`; used only for the
  Secure Boot negative test.

There is no third-party bootloader: the kernel EFI stub is the UEFI
executable. Kernel builds embed a build timestamp, so each rebuild produces a
different `bzImage`/ISO hash even with unchanged sources. `.nxp`/`.nxu`
artifacts are deterministic for a given development update signing key.

## 3. Automated tests

```bash
make test
```

Runs, in order:

1. `tests/package_test.py` (`make test-package`) - signed NXPKG2 package
   reproducibility/signature/tamper test.
2. `tests/update_test.py` (`make test-update`) - signed NXUPD1 update bundle
   reproducibility/signature/tamper/wrong-key test.
3. `tests/qemu_boot_test.py` - Phase 2 Secure Boot boot/regression test.
4. `tests/qemu_userland_test.py` (`make test-userland`) - Phase 3 interactive
   login/shell/sandbox/package/network test over the QEMU serial console.
5. `tests/qemu_m4_test.py` (`make test-m4`) - Phase 4 interactive signed
   package/app/update/rollback test over the QEMU serial console (uses the
   `mawax-rootfs-shell.ext4` variant).
6. `tests/qemu_m5_test.py` (`make test-m5`) - Phase 5 graphical splash/login/
   desktop software-render test with 1280x720 screenshots, serial-driven
   commands and QEMU monitor screendumps (uses the default desktop rootfs).

### 3.1 Signed package reproducibility test

`tests/package_test.py` builds the demo package twice into isolated temp
directories with `scripts/build-packages.py`, requires byte-identical package
and manifest output, compares against `build/packages/`, parses the 64-byte
Ed25519 signature prefix + `NXPKG2` body, verifies the signature with
`openssl pkeyutl` against the development update public key, validates the
BLAKE2b-256 payload digest and sorted path order, and flips one payload byte to
prove digest/signature checks detect tampering. Evidence:
`build/artifacts/m4-package-test.json`. Verified result: `mawax-hello-1.0.nxp`
285 bytes, signature verified, BLAKE2b-256
`5362e991aaeface60c861641a42f4f33a6d3b5b2a3fb1d23de5eb2b72a3a261b`, PASS.

### 3.2 Signed update bundle test

`tests/update_test.py` builds the app packages, hello 1.1 and
`mawax-update-1.1.nxu` twice, checks deterministic output and tracked
artifacts, verifies the bundle Ed25519 signature and each embedded package's
signature/digest and filename with OpenSSL and the development public key, and
confirms tampered bundle/package contents and a wrong key are rejected.
Evidence: `build/artifacts/m4-update-test.json`. Verified result: bundle 10589
bytes, `NXUPD1` version 1.1, two signed packages, PASS.

### 3.3 Phase 2 Secure Boot boot test

`tests/qemu_boot_test.py`:

- Locates Secure Boot OVMF (`OVMF_CODE_4M.secboot.fd` +
  `OVMF_VARS_4M.fd` on the verification machine).
- Builds a per-run OVMF variable store (`virt-fw-vars`) enrolling the MAWAX
  development PK/KEK/db and enabling Secure Boot.
- Copies `build/mawax-rootfs.ext4` to a private temp file used for both
  signed boots (the build artifact stays unchanged).
- QEMU `q35`, 2048 MB RAM, 2 vCPU, Secure Boot OVMF pflash, `-vga std`,
  `-nic none`, signed ISO as CD-ROM, rootfs copy as virtio-blk
  (`/dev/vda`), `-display none`, serial to log, QEMU monitor on a Unix socket.
- Accelerator: KVM if `/dev/kvm` is readable/writable, otherwise
  `tcg,thread=multi -cpu max`. Override with `MAWAX_ACCEL=kvm|tcg`.
- **Boot 1** waits for `MAWAX SYSTEM READY`, waits for the supervision probe
  to finish its restart cycle, and checks:
  - stage 1: `mounted ext4 root /dev/vda`, `switching to /sbin/mawax-init`
  - banner: `MAWAX OS`, `Independent Linux-based Operating System`,
    `Kernel: Linux 6.18.70 x86_64`,
    `Init: mawax-init (PID 1, system manager)`
  - boot report: `boot-count=1`, `kernel=Linux 6.18.70 x86_64`,
    `root=/dev/vda fstype=ext4`, `secure-boot=1`, `lockdown=integrity`
  - services: `heartbeat` started/running, `restart-probe` attempt 1 exits
    (`service restart-probe exited status=0`), manager logs
    `restarting daemon restart-probe`, attempt 2 logs stable
  - `MAWAX SYSTEM READY`
- Captures the framebuffer via QEMU monitor `screendump` (PPM), converts to
  PNG, and requires at least 100 non-black and 100 bright pixels (retries
  screendump up to 3 times).
- **Boot 2** boots the same signed ISO again with the same rootfs copy and
  requires the same lifecycle markers plus `boot-count=2`, proving
  persistence across reboots.
- **Negative Secure Boot test** boots `build/mawax-unsigned.iso` under the
  same Secure Boot firmware/variable store and requires OVMF to reject it
  (`Access Denied`, `Security Violation` or `No bootable option`) and
  requires no MAWAX userspace output.
- Fails on kernel/init panic text (`Kernel panic`, `not syncing`,
  `Failed to execute /init`, `Initramfs unpacking failed`,
  `end Kernel panic`, `MAWAX BOOT FAILED`, `mawax-init: ERROR`).

Evidence written to `build/artifacts/`:

| File | Content |
| --- | --- |
| `m2-serial-boot1.log` | Signed boot 1 serial console output |
| `m2-serial-boot2.log` | Signed boot 2 serial output (boot-count=2) |
| `m2-serial-unsigned.log` | Unsigned ISO Secure Boot rejection output |
| `m2-boot.png` | Framebuffer screenshot after boot 1 |
| `m2-boot-test.json` | Pass/fail, timings, checks, framebuffer stats, hashes |
| `m2-qemu-boot1.log`, `m2-qemu-boot2.log` | QEMU stdout/stderr |

Verified result on 2026-12-23 (TCG):

```
[mawax-test] [boot1] Booting mawax.iso with Secure Boot OVMF, 2048 MB RAM, 2 vCPU
[mawax-test] [boot2] Booting mawax.iso with Secure Boot OVMF, 2048 MB RAM, 2 vCPU
[mawax-test] [sb-negative] Booting unsigned ISO under Secure Boot (expect firmware rejection)
...
[mawax-test] MAWAX-BOOT-REPORT: boot-count=1
[mawax-test] MAWAX-BOOT-REPORT: root=/dev/vda fstype=ext4 options=rw,relatime
[mawax-test] MAWAX-BOOT-REPORT: secure-boot=1
[mawax-test] MAWAX-BOOT-REPORT: lockdown=integrity
[mawax-test] MAWAX SYSTEM READY
[mawax-test] Boot 2 key lines:
[mawax-test]   MAWAX-BOOT-REPORT: boot-count=2
[mawax-test]   MAWAX-BOOT-REPORT: secure-boot=1
[mawax-test] MAWAX-BOOT-REPORT: lockdown=integrity
[mawax-test] Secure Boot negative (unsigned ISO) firmware output:
[mawax-test]   BdsDxe: failed to load Boot0001 ... : Access Denied
[mawax-test] Framebuffer: 1280x800, nonblack pixels=26873, bright pixels=26873
[mawax-test] PASS: M2 Secure Boot, persistent rootfs (2 boots), services and unsigned rejection verified in 28.9s
```

Useful environment overrides: `MAWAX_TEST_MEM` (default 2048),
`MAWAX_TEST_TIMEOUT` (default 150), `MAWAX_TEST_NEG_TIMEOUT` (default 25),
`MAWAX_ACCEL`, `MAWAX_ARTIFACT_DIR` (default `<repo>/build`),
`MAWAX_BUILD_DIR` (default `~/.cache/mawax-os/build`), `MAWAX_KEY_DIR`
(default `~/.cache/mawax-os/build/secureboot-keys`).

### 3.4 Phase 3 interactive userland test

`tests/qemu_userland_test.py` (`make test-userland`, also part of `make test`)
boots the signed ISO under Secure Boot OVMF with a private rootfs copy,
2048 MB RAM, 2 vCPU, `-nic none`, and a QEMU serial Unix socket. It drives the
console as a user would and verifies:

- boot reaches `MAWAX SYSTEM READY`, `MAWAX-LOGIN: ready` and the
  `mawax login: ` prompt; PID 1 logs
  `network policy default-deny active (seccomp-BPF, inherited by all userland)`;
- wrong root password is rejected (`MAWAX-AUTH: login failed user=root`,
  `Login incorrect`) and correct root password logs in:
  `MAWAX-AUTH: login ok user=root uid=0 gid=0`,
  `MAWAX-SH: session user=root uid=0 gid=0 cwd=/root`;
- root shell built-ins `id`, `uname`, `pwd`, `help`, `echo`, `cd` and external
  `mkdir`/`ls`;
- `mawax-pkg list` empty, `mawax-pkg verify /var/lib/mawax/packages/mawax-hello-1.0.nxp`
  (digest `5362e991...`, signed=ed25519), `install` (extracts two files,
  updates DB), idempotent re-install (`already installed`), `cat` of extracted
  payload as root and as the unprivileged account;
- unsandboxed `mawax-probe`: allowed and denied fixtures readable, socket
  blocked with `EPERM` (errno=1) from the PID-1-inherited filter;
- `mawax-sandbox --ro /usr/bin/mawax-probe --ro /etc/mawax/probe-allowed --
  /usr/bin/mawax-probe`: policy applied (`landlock_abi=7 seccomp=1`), allowed
  fixture readable, denied fixture `errno=13` (`EACCES`), socket `errno=1`;
- `exit` logs `MAWAX-SH: session ended` and PID 1 logs
  `restarting daemon login`, returning to the login prompt;
- unprivileged login `mawax` / `mawax-user`: `uid=1000 gid=1000`,
  `cwd=/home/mawax`, `users.conf` read denied, package install denied
  (`install requires root (uid=1000)`), payload readable, `mkdir`/`ls` in own
  home, sandbox probe with uid 1000 and same denied/socket results, `echo`,
  `exit` and login restart again;
- passwords (`mawax-dev`, `mawax-user`, `wrong-password`) must not appear in
  the serial transcript; no panic/error markers.

Evidence written to `build/artifacts/`:

| File | Content |
| --- | --- |
| `m3-userland-serial.log` | Full interactive serial transcript |
| `m3-userland-test.json` | Pass/fail, timing, transcript entries, image hashes, failure reasons |
| `m3-package-test.json` | Package reproducibility/digest/tamper results |
| `m3-qemu.log` | QEMU stdout/stderr |

Verified result on 2026-12-24 (TCG): PASS in ~9 s. Environment overrides:
`MAWAX_M3_TIMEOUT` (default 180), `MAWAX_M3_MARKER_TIMEOUT` (default 30),
`MAWAX_TEST_MEM` (default 2048), `MAWAX_ACCEL`, `MAWAX_ARTIFACT_DIR`,
`MAWAX_KEY_DIR`.

### 3.5 Phase 4 signed update and application test

`tests/qemu_m4_test.py` (`make test-m4`, also part of `make test`) boots the
signed ISO under Secure Boot OVMF with a private rootfs copy and drives the
serial console to verify:

- signed package verification (`signed=ed25519`) for `mawax-hello-1.0.nxp`
  and `mawax-app-welcome-1.0.nxp`, and rejection of the staged tampered
  package with `reason=signature`;
- `mawax-pkg install` of hello 1.0 and welcome 1.0, signing/public key and
  payload files present;
- `mawax-app run welcome` as root and as uid 1000: launcher logs
  `MAWAX-APP: policy applied app=welcome landlock_abi=7 seccomp=1 ro=2 rw=1`,
  the app logs `MAWAX-WELCOME: version=1.0 ... denied=ok socket=blocked
  state=written`, `users.conf` is denied, sockets blocked, per-user state
  written under `~/.local/share/welcome/state.txt`;
- tampered update bundle rejected with `signature verification failed` and no
  changes, then `mawax-update apply /var/lib/mawax/updates/mawax-update-1.1.nxu`
  succeeds (`version=1.1 packages=2 files=6 rollback=available`), hello and
  welcome are 1.1, package copies/DB/state exist;
- `mawax-update rollback` restores 1.0 files, removes new 1.1 package copies
  and changelog, and restores the DB/state (`rolled back files=10`);
- uid 1000 cannot apply or roll back (`requires root (uid=1000)`);
- unprivileged `mawax-app run welcome` still works (state written for uid
  1000); passwords never appear in the serial transcript.

Evidence written to `build/artifacts/`:

| File | Content |
| --- | --- |
| `m4-qemu-test.json` | Pass/fail, timing, checks, image hashes, failure reasons |
| `m4-userland-serial.log` | Full interactive serial transcript |
| `m4-qemu.log` | QEMU stdout/stderr |

Environment overrides: `MAWAX_M4_TIMEOUT`, `MAWAX_M4_MARKER_TIMEOUT`,
`MAWAX_TEST_MEM` (default 2048), `MAWAX_ACCEL`, `MAWAX_ARTIFACT_DIR`,
`MAWAX_KEY_DIR`.

### 3.6 Phase 5 graphical desktop test

`tests/qemu_m5_test.py` (`make test-m5`, also part of `make test`) boots the
signed ISO with a private copy of the default desktop rootfs under Secure Boot
OVMF, 2048 MB RAM, 2 vCPU, `-nic none`, `-device VGA,edid=on,xres=1280,yres=720`,
serial Unix socket and a QEMU monitor Unix socket for `screendump`. It verifies:

- `MAWAX-BOOT-REPORT: secure-boot=1`, `lockdown=integrity`, the `splash`
  oneshot, `MAWAX-SPLASH: rendered ... logical=1280x720 render_ms=...
  hold_ms=2500`, and `service splash exited status=0`; captures the splash
  screenshot before login starts;
- `MAWAX-GUI: screen stage=credentials` and `MAWAX-LOGIN: ready`, captures
  the login screenshot;
- wrong password for `mawax`: `stage=password`, `stage=error`,
  `MAWAX-AUTH: login failed user=mawax`, `Login incorrect`, next prompt;
  captures the error screenshot (password absent from transcript/evidence);
- correct `mawax`/`mawax-user`: `stage=password`, `stage=verifying`,
  `stage=granted`, `MAWAX-AUTH: login ok user=mawax uid=1000 gid=1000
  session=desktop`, `MAWAX-DESKTOP: compositor ready width=1280 height=720
  bpp=32 logical=1280x720 uid=1000 ...`, idle memory line `MAWAX-DESKTOP:
  memory mem_total_kb=...`; captures the desktop Welcome view;
- serial commands `2` files, `3` terminal, `4` settings, `5` about, `0` close,
  `1` welcome, `t` theme switch to violet (`last=THEME -> VIOLET`), `bogus`
  unknown command (`last=UNKNOWN COMMAND: bogus`), `q` quit
  (`MAWAX-DESKTOP: exit frames=9 ...`), capturing a screenshot after each
  visual state;
- PID 1 logs `service login exited status=0`, `restarting daemon login`, and
  the graphical login screen returns; the second login screenshot must be
  pixel-identical to the first;
- all 11 screenshots are 1280x720, with >= 500,000 non-black pixels, >= 2,000
  bright pixels, >= 20 sampled colours; splash/login/error/app/theme frames
  have distinct raster SHA-256 hashes; teal vs violet accent-strip pixels are
  checked exactly; panel/card pixel checks;
- idle memory from `/proc/meminfo` is within the 512 MB budget, every recorded
  `render_ms` is <= 1000 ms, and signed ISO size is <= 2 GB;
- passwords (`mawax-user`, `phase5-wrong-secret`) must not appear in the
  serial transcript or recorded entries; unexpected error/panic text fails the
  test.

Evidence written to `build/artifacts/`:

| File | Content |
| --- | --- |
| `m5-splash.png`, `m5-login.png`, `m5-login-error.png` | Boot splash, graphical login and login error frames |
| `m5-desktop-welcome.png`, `m5-desktop-files.png`, `m5-desktop-terminal.png`, `m5-desktop-settings.png`, `m5-desktop-about.png`, `m5-desktop-empty.png`, `m5-desktop-violet.png` | Desktop shell views, themes and window-close frame |
| `m5-relogin.png` | Login screen after quitting the desktop (pixel-identical check) |
| `m5-desktop-serial.log` | Full serial transcript |
| `m5-desktop-test.json` | Pass/fail, timings, render ms values, idle memory, screenshot stats/hashes, event log, failure reasons |
| `m5-qemu.log` | QEMU stdout/stderr |

Environment overrides: `MAWAX_M5_TIMEOUT` (default 180),
`MAWAX_M5_MARKER_TIMEOUT` (default 30), `MAWAX_TEST_MEM` (default 2048),
`MAWAX_ACCEL`, `MAWAX_ARTIFACT_DIR`, `MAWAX_KEY_DIR`.

Verified result on 2026-12-25 (TCG, Secure Boot OVMF): PASS in 16.33 s;
splash ready 5.05 s, desktop ready 11.07 s after boot start; `render_ms` values
`[31, 39, 39, 41, 39, 36, 37, 37, 77, 78, 77, 77, 73, 50, 74, 76, 81, 38]`
(max 81 ms); idle memory 48,776 kB used of 2,009,152 kB (budget 524,288 kB);
ISO 101,042,176 bytes; all 11 screenshots 1280x720 with 921,600 non-black
pixels.

Note: `make test` as a whole passed on 2026-12-25 with package test PASS,
update test PASS, M2 boot test PASS (33.6 s), M3 userland PASS (11.5 s), M4
update/app PASS (10.4 s) and M5 desktop PASS (16.3 s, TCG). `make debug`
passed on the shell-session rootfs variant.

## 4. GDB debug verification

```bash
make debug
```

Runs `tests/qemu_debug_test.py`:

1. Reads expected symbol addresses for `start_kernel` and `kernel_init` from
   `build/kernel/System.map`; fails if the tracked config enables KASLR.
2. Creates Secure Boot OVMF vars with the MAWAX development keys and a
   temp rootfs copy.
3. Starts the signed ISO under Secure Boot OVMF with the same machine/display
   options as the boot test plus the rootfs virtio-blk disk,
   `-gdb tcp:127.0.0.1:<free port>` and `-S` (vCPU paused at reset).
4. Runs GDB in batch mode with `build/kernel/vmlinux`, connects, sets a
   hardware breakpoint on `start_kernel`, continues, records `$rip`, deletes
   it, sets a hardware breakpoint on `kernel_init`, continues, records
   `$rip`, and detaches.
5. Requires both breakpoints at the expected addresses and `MAWAX_DEBUG_OK`.

Hardware breakpoints are used because the CPU starts in firmware/reset state
before kernel page tables exist; hardware execution breakpoints use debug
registers and fire once the kernel reaches that address.

Evidence written to `build/artifacts/`:

- `m2-debug-gdb.log` - GDB transcript
- `m2-debug-serial.log` - serial output captured during the session
- `m2-debug-test.json` - expected/observed addresses and pass/fail
- `m2-debug-qemu.log` - QEMU output

Verified result (symbol addresses depend on the exact kernel/initramfs build;
always derive them from the current `System.map`):

```
[mawax-debug] symbol start_kernel = 0xffffffff81c8d8e0
[mawax-debug] symbol kernel_init = 0xffffffff8167b510
[mawax-debug] Thread 1 hit Breakpoint 1, 0xffffffff81c8d8e0 in start_kernel ()
[mawax-debug] MAWAX_BREAK start_kernel rip=0xffffffff81c8d8e0 expected=0xffffffff81c8d8e0
[mawax-debug] Thread 1 hit Breakpoint 2, 0xffffffff8167b510 in kernel_init ()
[mawax-debug] MAWAX_BREAK kernel_init rip=0xffffffff8167b510 expected=0xffffffff8167b510
[mawax-debug] MAWAX_DEBUG_OK
[mawax-debug] PASS: GDB breakpoints verified in 7.1s
```

(From the 2026-12-24 run; symbol addresses change with each kernel
build/initramfs change, always use the current `System.map`.)

### Manual interactive GDB session

```bash
# Terminal (WSL)
cd "/mnt/c/Users/Dave/Documents/Projects/MAWAX OS"
make iso

# Prepare per-run Secure Boot vars and a temp rootfs copy for manual use
TMP=/tmp/mawax-manual
rm -rf "$TMP"; mkdir -p "$TMP"
cp build/mawax-rootfs.ext4 "$TMP/rootfs.ext4"
KEYDIR="$HOME/.cache/mawax-os/build/secureboot-keys"
virt-fw-vars --input /usr/share/OVMF/OVMF_VARS_4M.fd \
  --output "$TMP/vars.fd" \
  --set-pk 4e45584f-5241-0001-0001-000000000001 "$KEYDIR/pk.crt" \
  --add-kek 4e45584f-5241-0002-0002-000000000002 "$KEYDIR/kek.crt" \
  --add-db 4e45584f-5241-0003-0003-000000000003 "$KEYDIR/db.crt" \
  --secure-boot

qemu-system-x86_64 -machine q35 -accel tcg,thread=multi -cpu max \
  -m 2048 -smp 2 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.secboot.fd \
  -drive if=pflash,format=raw,file="$TMP/vars.fd" \
  -drive file="$TMP/rootfs.ext4",if=none,id=mawax-root,format=raw,cache=writeback \
  -device virtio-blk-pci,drive=mawax-root \
  -vga std -nic none -cdrom build/mawax.iso -boot d -display none \
  -serial file:/tmp/mawax-manual-serial.log -gdb tcp:127.0.0.1:1234 -S

# Second terminal (WSL)
gdb -q build/kernel/vmlinux
(gdb) target remote 127.0.0.1:1234
(gdb) hbreak start_kernel
(gdb) continue
(gdb) info registers rip
(gdb) detach
(gdb) quit
```

The kernel has no DWARF debug info (`CONFIG_DEBUG_INFO` unset), so GDB
resolves symbols and function names but not source lines or locals. Enabling
DWARF would grow the kernel and build time.

## 5. Interactive QEMU boot

```bash
make run
```

Uses `scripts/run-qemu.sh`: creates Secure Boot OVMF vars with MAWAX keys,
uses `build/mawax.iso`, attaches a persistent runtime rootfs copy at
`~/.cache/mawax-os/build/run-rootfs.ext4` as virtio-blk, and opens a QEMU
window via WSLg if available (serial multiplexed in terminal); otherwise
serial-only. Quit with `Ctrl-A` then `x`.

At the `mawax login:` prompt use the development accounts from section 2.3a
(`root`/`mawax-dev` or `mawax`/`mawax-user`); passwords are not echoed.
Inside the shell try `id`, `whoami`, `pwd`, `uname`, `mawax-pkg
verify /var/lib/mawax/packages/mawax-hello-1.0.nxp`, `mawax-pkg install
/var/lib/mawax/packages/mawax-hello-1.0.nxp` (root only), `mawax-pkg list`,
`mawax-probe`, `mawax-sandbox --ro /usr/bin/mawax-probe --ro
/etc/mawax/probe-allowed -- /usr/bin/mawax-probe`, `mawax-app run welcome`,
and (as root) `mawax-update status|apply|rollback` with
`/var/lib/mawax/updates/mawax-update-1.1.nxu`.

Environment variables: `MAWAX_DISPLAY` (default `gtk`), `MAWAX_MEM`
(default `2048`), `MAWAX_CPUS` (default `2`), `MAWAX_SERIAL` (default
`mon:stdio`), `MAWAX_ACCEL`, `MAWAX_FRESH=1` (reset runtime rootfs copy),
`MAWAX_ISO_OVERRIDE`.

## 6. Clean

```bash
make clean                 # removes build/ (artifacts/evidence); keeps WSL cache
bash scripts/clean.sh --all # also removes ~/.cache/mawax-os/build
```

`--all` removes the kernel source/cache, kernel objects, development Secure
Boot/update keys and runtime rootfs copy. The next build regenerates keys and
re-signs the ISO/packages/update bundle.

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| `missing required command: ...` | Run `sudo bash scripts/setup-wsl.sh` |
| `Secure Boot OVMF firmware not found` | `sudo apt-get install -y ovmf`; `make doctor` should show `OVMF Secure Boot` |
| `Secure Boot key missing: .../db.crt` | Run `make keys` (or `make iso`, which generates keys automatically) |
| Signed ISO shows `Access Denied` under Secure Boot OVMF | OVMF vars were not enrolled with the same db key that signed the image, or the ISO is the unsigned companion; rebuild with `make iso` so keys, vars and signature align |
| Unsigned ISO boots MAWAX under Secure Boot | OVMF variable store did not enable Secure Boot / PK; verify `virt-fw-vars --secure-boot` and use `OVMF_CODE_4M.secboot.fd` |
| `required kernel option ... was not applied` | Fragment requested an option whose dependency is missing; inspect `~/.cache/mawax-os/build/kernel-out/.config` and fix the fragment |
| `kernel tarball checksum mismatch` | Download corrupted or upstream URL changed; the script removes the bad partial file and fails. Do not bypass the checksum |
| `/bin/sh: cd: can't cd to .../MAWAX` | Spaces in repo path break some Kbuild helpers; `scripts/build-kernel.sh` runs kernel make from the space-free cache directory |
| Boot report says `secure-boot=unknown` or `lockdown=unavailable` | System manager failed to mount securityfs/efivarfs at `/run/mawax/{security,efivars}` on a non-UEFI or misconfigured firmware; check `/run/mawax` mount errors in serial log |
| Boot report says `boot-count=1` on second boot | Rootfs copy was not reused between boots or was mounted read-only; the test intentionally copies once and attaches the same writable file for both boots |
| `mawax-init: ERROR: cannot read /etc/mawax/services.conf` | Root filesystem image was not built from `rootfs/`/`system/` or `/dev/vda` is not the MAWAX rootfs; rebuild `make rootfs iso` |
| Test fails with `QEMU exited early` | Inspect `build/artifacts/m2-qemu-boot*.log` and serial logs; check Secure Boot vars, ISO signing and rootfs image |
| `gdb ... timed out waiting for breakpoints` | Check `m2-debug-serial.log` / `m2-debug-qemu.log`; ensure KASLR is off and signed kernel was loaded (Secure Boot works) |
| Blank framebuffer screenshot | Ensure `CONFIG_FB_EFI=y`, `CONFIG_FRAMEBUFFER_CONSOLE=y`, `-vga std` in use, and monitor screendump succeeded (test retries up to 3 times) |
| M3/M4 test times out at login prompt | Check `build/artifacts/m3-userland-serial.log` / `m4-userland-serial.log`; confirm `/sbin/mawax-login` is in `services.conf` and `/etc/mawax/users.conf` was generated (rebuild `make rootfs iso`). Argon2id with `m=16384` takes a moment under TCG |
| M3/M4 `mawax-pkg verify` fails | Ensure the package was staged (rebuild `make rootfs iso`) and `update.pub` was staged; tampered fixtures must fail with `reason=signature` |
| M4 `mawax-app` exits 126 | Profile must exist at `/etc/mawax/apps/<app>.conf` with matching `name=`, valid absolute `exec=` and readable `ro=`/`rw=` paths; check `m4-userland-serial.log` for the failing stage |
| M4 update apply fails with certificate/signature error | Ensure `build/updates/mawax-update-1.1.nxu` was built with the same development key as `/etc/mawax/update.pub`; remove `~/.cache/mawax-os/build/update-keys` and rebuild only if intentionally rotating the dev key |
| M5 says `cannot open framebuffer (fd 3 or /dev/fb0)` | The desktop expects login to pass the root-opened fb as fd 3; running it manually requires root `/dev/fb0` access and `CONFIG_FB_DEVICE=y` |
| M5 fails `required kernel option CONFIG_FB_DEVICE=y` or `/dev/fb0` missing | Apply the updated kernel fragment/config and rebuild `make kernel iso` |
| M5 timeout waiting for `MAWAX-GUI: screen stage=credentials` | Check `m5-desktop-serial.log` and `m5-qemu.log`; ensure EDID requested 1280x720, `/dev/fb0` exists, and the default rootfs has `session.conf=desktop` (shell variant intentionally skips graphical login) |
| M5 screenshot mismatch / `second login screen is not pixel-identical` | Software rendering is deterministic; check for leftover console output overwriting the framebuffer after oneshots or a changed desktop/login draw path |
| M3/M4 test runs in desktop mode or times out | Those tests must use `build/mawax-rootfs-shell.ext4`; the boot test uses the default desktop rootfs and its screenshot is the graphical login |
| Laptop USB keyboard/mouse/flash drive does not work | Expected in Phase 5: `CONFIG_USB_SUPPORT` is unset and no xHCI/EHCI/UHCI, USB HID or USB storage drivers are enabled; hardware enablement is roadmap Phase 6B |
| Laptop does not see internal disk / cannot boot from USB installer | Expected: only virtio-blk root `/dev/vda` is supported; no SATA/AHCI, NVMe, MMC drivers, real-disk installer or physical Secure Boot key enrollment yet (roadmap Phase 6A installer first, then Phase 6B hardware) |
| There is no “Install MAWAX OS” menu / cannot install to disk | Expected: the installer program, disk partitioning, UEFI boot entry and install-time account setup are planned as roadmap Phase 6A; current ISO is a QEMU live/test image with fixed development credentials |
| Desktop not usable on physical laptop | Expected: only EFI framebuffer + serial input are enabled; no evdev keyboard/touchpad, GPU/DRM, backlight or ACPI power drivers |
| Brave/browser missing or cannot browse in Phase 5 | Expected: no browser or third-party desktop software is installed. **Brave is the planned target browser** in roadmap Phase 7, not yet integrated; the image also has no network stack/NIC drivers or exposed network (`-nic none`, default-deny seccomp), and no browser security/performance claim is made |
| Settings has no editable controls / Appearance only toggles teal-violet | Expected in Phase 5: the built-in Settings view is read-only status (display/layout/renderer/theme/compositor/input) and `t` only toggles teal/violet. Functional Settings/Appearance (light/dark, wallpaper, accents, fonts, panel/dock, etc.) is planned for roadmap Phase 8 |
| No Wi-Fi networks / no Bluetooth / cannot pair a device | Expected in Phase 5: no Wi-Fi/Bluetooth/Ethernet driver, firmware, HCI/wireless stack, supplicant or settings UI exists; the image boots with `-nic none` and default-deny network. Connectivity is planned as roadmap Phase 9 after Phase 6B hardware enablement; no Wi-Fi/Bluetooth claim is made |
| No sound, brightness, battery, multi-monitor or keyboard/mouse settings | Expected: audio, ACPI battery/power, GPU/DRM and input drivers are not enabled and the UI is serial-only; hardware enablement is Phase 6B and user-facing settings are Phase 8 |
| M3 probe socket returns something other than `errno=1` | PID 1 must install the default-deny seccomp filter before spawning services; check the serial line `network policy default-deny active` and that `CONFIG_SECCOMP_FILTER=y` was applied |
| M3 sandbox allowed read fails or denied read succeeds | Landlock rules only grant `--ro`/`--rw` paths; ensure both `/usr/bin/mawax-probe` and `/etc/mawax/probe-allowed` are passed as `--ro` and that `CONFIG_SECURITY_LANDLOCK=y` is set |
| Kernel link fails with `undefined __reqsk_free` when enabling seccomp | Linux 6.18 `SECCOMP_FILTER` requires `CONFIG_NET` and the network core links against IPv4; enable `CONFIG_INET=y` but keep IPv6/UNIX/PACKET/NETDEVICES/NIC drivers off (see fragment), then rebuild |

## Verification environment

- Host: Windows with WSL2, Ubuntu 24.04 LTS (Noble), kernel
  `6.18.58.1-microsoft-standard-WSL2`, 8 CPUs.
- Kernel build: upstream Linux `6.18.70`, GCC 13.3.0 (Ubuntu
  13.3.0-6ubuntu2~24.04.2), binutils 2.42.
- Secure Boot OVMF pflash firmware
  (`/usr/share/OVMF/OVMF_CODE_4M.secboot.fd` + `OVMF_VARS_4M.fd`), MAWAX
  development PK/KEK/db enrolled via `virt-fw-vars 24.1.1`.
- QEMU `q35`, 2048 MB RAM, 2 vCPU, `-vga std`, `-nic none`, TCG
  (`/dev/kvm` not accessible to the `dave` user).
- Phase 3/4 userland tests: serial console driven over a QEMU Unix socket
  (`-serial unix:...,server=on,wait=off`); Landlock ABI reported 7; Argon2
  objects built from pinned PHC source `20190702`; TweetNaCl object built from
  pinned `20140427` source.
- Phase 5 desktop test: same Secure Boot OVMF setup with VGA EDID
  1280x720, serial console and QEMU monitor screendump; CPU software rendering;
  idle memory from `/proc/meminfo`; all 11 screenshots 1280x720 PNG evidence.
- **Physical laptops and peripheral ports are not tested.** Phase 5 QEMU uses
  emulated virtio-blk, VGA/EDID and serial only; no USB, SATA/AHCI, NVMe, MMC,
  evdev keyboard/touchpad, ACPI battery/power, GPU/DRM, audio or Wi-Fi/Bluetooth
  drivers are enabled (`CONFIG_USB_SUPPORT`, `CONFIG_DRM`, `CONFIG_MODULES`
  etc. are unset), and there is no real-disk/USB installer. Do not expect USB
  ports to work on physical laptops. Hardware enablement and a per-model
  laptop test matrix are planned in roadmap Phase 6B; no 100% compatibility
  across all laptop brands is claimed. The real install → reboot → sign-in →
  desktop flow on physical hardware additionally requires roadmap Phase 6A
  (installer program, disk partitioning, UEFI boot entry, install-time
  Argon2id account setup), which is not implemented yet.
- All results are from emulated QEMU/OVMF; physical hardware was not tested
  in Phase 5. FDE/LUKS2 + installer were not implemented due to missing host
  `cryptsetup` tooling (apt access blocked) and the kernel config lacking
  dm-crypt/LUKS2 options. Desktop interaction in tests is serial-driven because
  no keyboard/mouse/evdev stack is enabled. No browser/Brave tests exist in
  Phase 5; the planned Brave browser target (roadmap Phase 7) is not installed
  and has no acceptance evidence yet. No functional Settings/Appearance tests
  (roadmap Phase 8) or Wi-Fi/Bluetooth/network tests (roadmap Phase 9) exist;
  connectivity drivers/firmware/network stack/settings UI are all absent in
  Phase 5, so no settings or connectivity test evidence is claimed.

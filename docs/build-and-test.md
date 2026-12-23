# Building and testing NEXORA OS (Phase 2)

All Phase 2 commands are designed for an Ubuntu 24.04 WSL2 distribution on
Windows. The repository can live on the Windows drive (paths with spaces are
supported); kernel source, objects and development keys are cached inside the
WSL ext4 filesystem at `~/.cache/nexora-os/build`.

The WSL distribution is build/test tooling only. Nothing from the Ubuntu
rootfs is copied into the ISO or root filesystem image; the images contain
only the pinned upstream Linux kernel, its embedded NEXORA stage 1 initramfs,
the compiled NEXORA system binaries/rootfs overlay, and generated boot/root
structures.

## 1. One-time environment setup

From a WSL Ubuntu 24.04 shell:

```bash
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"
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
  cache  : /home/<user>/.cache/nexora-os/build
  output : /mnt/c/.../NEXORA OS/build
  keys   : /home/<user>/.cache/nexora-os/build/secureboot-keys
  KVM    : not available (QEMU will use TCG software emulation)  # or available

Phase 2 build environment: OK
```

### KVM (optional)

If `/dev/kvm` exists but your user is not in the `kvm` group, QEMU falls back
to TCG software emulation. The tests pass either way (about 29 s for the full
boot test and 4 s for the debug test in TCG on the verification machine).
To try KVM:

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
   `~/.cache/nexora-os/build/src/linux-6.18.70`.
2. `scripts/build-init.sh` - compiles `init/nexora_init.c` with GCC
   (`-ffreestanding -nostdlib -static -fno-pie -mno-red-zone ...`), audits the
   ELF for undefined symbols and dynamic loader, stages
   `/init`, `/dev`, `/proc`, `/sys`, `/tmp`, `/newroot`, and writes a
   deterministic newc `initramfs.cpio` (~12 KB).
3. Applies the tracked config `kernel/config/nexora-x86_64.config` (or derives
   one from `nexora-x86_64.fragment` if the tracked file is absent), sets
   `CONFIG_INITRAMFS_SOURCE` to the cache cpio path, runs `olddefconfig`,
   checks required options, builds `bzImage`, and copies artifacts to
   `build/kernel/`:
   - `bzImage` (~3.0 MB) and `bzImage.sha256`
   - `System.map`
   - `vmlinux` (unstripped ELF for GDB)
   - `config` (normalized copy)

First full build: about three minutes on 8 cores. Incremental kernel rebuilds
after changing the stage 1 init or config: seconds (but still phony: each
`make kernel`/`make iso` rebuilds and changes the embedded build timestamp).

#### Updating the kernel configuration

- Edit the seed fragment: `kernel/config/nexora-x86_64.fragment`.
- Delete or move the tracked resolved config, then regenerate it:

```bash
mv kernel/config/nexora-x86_64.config /tmp/nexora-config.old
NEXORA_WRITE_CONFIG=1 make kernel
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
`CONFIG_STRICT_KERNEL_RWX=y`), builds, and writes the normalized resolved
config back to `kernel/config/nexora-x86_64.config` with
`CONFIG_INITRAMFS_SOURCE=""`.

If an option is silently dropped due to a missing dependency, the build stops
with `ERROR: required kernel option CONFIG_... was not applied` - fix the
fragment rather than ignoring it.

Note: when the tracked config exists, the build always uses it; the fragment
is only a seed for regeneration. Keep both in sync by regenerating from the
fragment as above.

### 2.2 Secure Boot development keys

```bash
make keys
```

Generates (once) PK, KEK and db RSA-3072/SHA-256 X.509 certificates in
`~/.cache/nexora-os/build/secureboot-keys/` using `openssl`. Keys are 0600;
certificates are 0644. They are never committed to Git or copied into the ISO.
`scripts/build-iso.sh` calls `ensure_secureboot_keys` automatically. These
are **development keys**; production custody/enrollment is a later milestone.
To regenerate keys, remove the key directory (or `scripts/clean.sh --all`)
and rebuild the ISO.

### 2.3 System binaries and persistent root filesystem

```bash
make system
make rootfs
```

`scripts/build-system.sh` compiles four freestanding ELF64 binaries with no
libc (audited for no dynamic loader / no undefined symbols):

- `nexora-init` (~11 KB) - system manager PID 1 after switch-root
- `nexora-boot-report` (~10 KB) - oneshot boot report
- `nexora-heartbeat` (~9 KB) - heartbeat daemon
- `nexora-restart-probe` (~9 KB) - daemon restart probe

`scripts/build-rootfs.sh` stages `rootfs/` plus those binaries into the
`/sbin` and `/usr/libexec` paths, normalizes ownership to root:root inside
`fakeroot`, creates `build/nexora-rootfs.ext4` (64 MB, ext4, label
`NEXORA_ROOT`, fixed UUID), verifies it with `e2fsck -fn`, and writes
`nexora-rootfs.ext4.sha256`. The root image contains no host libraries,
Ubuntu userland or distribution packages.

### 2.4 ISO

```bash
make iso
```

This requires the kernel, rootfs and keys and produces:

- `build/nexora.iso` (~97 MB) + `.sha256` - Secure Boot signed image
  - internal 32 MB FAT16 EFI image `boot/efi.img` carrying
    `EFI/BOOT/BOOTX64.EFI` = the Linux kernel EFI stub signed with the NEXORA
    development `db` key (`sbsign`, verified with `sbverify`);
  - `/nexora/rootfs.ext4` - persistent root filesystem image;
  - `/NEXORA.txt` - image notes;
  - El Torito no-emulation boot, hybrid GPT, volume ID `NEXORA_OS`.
- `build/nexora-unsigned.iso` (~97 MB) + `.sha256` - same layout with the
  unsigned kernel EFI stub, volume ID `NEXORA_OS_UNSIGNED`; used only for the
  Secure Boot negative test.

There is no third-party bootloader: the kernel EFI stub is the UEFI
executable. Kernel builds embed a build timestamp, so each rebuild produces a
different `bzImage`/ISO hash even with unchanged sources.

## 3. Automated boot test

```bash
make test
```

Runs `tests/qemu_boot_test.py`:

- Locates Secure Boot OVMF (`OVMF_CODE_4M.secboot.fd` +
  `OVMF_VARS_4M.fd` on the verification machine).
- Builds a per-run OVMF variable store (`virt-fw-vars`) enrolling the NEXORA
  development PK/KEK/db and enabling Secure Boot.
- Copies `build/nexora-rootfs.ext4` to a private temp file used for both
  signed boots (the build artifact stays unchanged).
- QEMU `q35`, 2048 MB RAM, 2 vCPU, Secure Boot OVMF pflash, `-vga std`,
  `-nic none`, signed ISO as CD-ROM, rootfs copy as virtio-blk
  (`/dev/vda`), `-display none`, serial to log, QEMU monitor on a Unix socket.
- Accelerator: KVM if `/dev/kvm` is readable/writable, otherwise
  `tcg,thread=multi -cpu max`. Override with `NEXORA_ACCEL=kvm|tcg`.
- **Boot 1** waits for `NEXORA SYSTEM READY`, waits for the supervision probe
  to finish its restart cycle, and checks:
  - stage 1: `mounted ext4 root /dev/vda`, `switching to /sbin/nexora-init`
  - banner: `NEXORA OS`, `Independent Linux-based Operating System`,
    `Kernel: Linux 6.18.70 x86_64`,
    `Init: nexora-init (PID 1, system manager)`
  - boot report: `boot-count=1`, `kernel=Linux 6.18.70 x86_64`,
    `root=/dev/vda fstype=ext4`, `secure-boot=1`, `lockdown=integrity`
  - services: `heartbeat` started/running, `restart-probe` attempt 1 exits
    (`service restart-probe exited status=0`), manager logs
    `restarting daemon restart-probe`, attempt 2 logs stable
  - `NEXORA SYSTEM READY`
- Captures the framebuffer via QEMU monitor `screendump` (PPM), converts to
  PNG, and requires at least 100 non-black and 100 bright pixels (retries
  screendump up to 3 times).
- **Boot 2** boots the same signed ISO again with the same rootfs copy and
  requires the same lifecycle markers plus `boot-count=2`, proving
  persistence across reboots.
- **Negative Secure Boot test** boots `build/nexora-unsigned.iso` under the
  same Secure Boot firmware/variable store and requires OVMF to reject it
  (`Access Denied`, `Security Violation` or `No bootable option`) and
  requires no NEXORA userspace output.
- Fails on kernel/init panic text (`Kernel panic`, `not syncing`,
  `Failed to execute /init`, `Initramfs unpacking failed`,
  `end Kernel panic`, `NEXORA BOOT FAILED`, `nexora-init: ERROR`).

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
[nexora-test] [boot1] Booting nexora.iso with Secure Boot OVMF, 2048 MB RAM, 2 vCPU
[nexora-test] [boot2] Booting nexora.iso with Secure Boot OVMF, 2048 MB RAM, 2 vCPU
[nexora-test] [sb-negative] Booting unsigned ISO under Secure Boot (expect firmware rejection)
...
[nexora-test] NEXORA-BOOT-REPORT: boot-count=1
[nexora-test] NEXORA-BOOT-REPORT: root=/dev/vda fstype=ext4 options=rw,relatime
[nexora-test] NEXORA-BOOT-REPORT: secure-boot=1
[nexora-test] NEXORA-BOOT-REPORT: lockdown=integrity
[nexora-test] NEXORA SYSTEM READY
[nexora-test] Boot 2 key lines:
[nexora-test]   NEXORA-BOOT-REPORT: boot-count=2
[nexora-test]   NEXORA-BOOT-REPORT: secure-boot=1
[nexora-test]   NEXORA-BOOT-REPORT: lockdown=integrity
[nexora-test] Secure Boot negative (unsigned ISO) firmware output:
[nexora-test]   BdsDxe: failed to load Boot0001 ... : Access Denied
[nexora-test] Framebuffer: 1280x800, nonblack pixels=26873, bright pixels=26873
[nexora-test] PASS: M2 Secure Boot, persistent rootfs (2 boots), services and unsigned rejection verified in 28.9s
```

Useful environment overrides: `NEXORA_TEST_MEM` (default 2048),
`NEXORA_TEST_TIMEOUT` (default 150), `NEXORA_TEST_NEG_TIMEOUT` (default 25),
`NEXORA_ACCEL`, `NEXORA_ARTIFACT_DIR` (default `<repo>/build`),
`NEXORA_BUILD_DIR` (default `~/.cache/nexora-os/build`), `NEXORA_KEY_DIR`
(default `~/.cache/nexora-os/build/secureboot-keys`).

## 4. GDB debug verification

```bash
make debug
```

Runs `tests/qemu_debug_test.py`:

1. Reads expected symbol addresses for `start_kernel` and `kernel_init` from
   `build/kernel/System.map`; fails if the tracked config enables KASLR.
2. Creates Secure Boot OVMF vars with the NEXORA development keys and a
   temp rootfs copy.
3. Starts the signed ISO under Secure Boot OVMF with the same machine/display
   options as the boot test plus the rootfs virtio-blk disk,
   `-gdb tcp:127.0.0.1:<free port>` and `-S` (vCPU paused at reset).
4. Runs GDB in batch mode with `build/kernel/vmlinux`, connects, sets a
   hardware breakpoint on `start_kernel`, continues, records `$rip`, deletes
   it, sets a hardware breakpoint on `kernel_init`, continues, records
   `$rip`, and detaches.
5. Requires both breakpoints at the expected addresses and `NEXORA_DEBUG_OK`.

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
[nexora-debug] symbol start_kernel = 0xffffffff81a308e0
[nexora-debug] symbol kernel_init = 0xffffffff815857b0
[nexora-debug] Thread 1 hit Breakpoint 1, 0xffffffff81a308e0 in start_kernel ()
[nexora-debug] NEXORA_BREAK start_kernel rip=0xffffffff81a308e0 expected=0xffffffff81a308e0
[nexora-debug] Thread 1 hit Breakpoint 2, 0xffffffff815857b0 in kernel_init ()
[nexora-debug] NEXORA_BREAK kernel_init rip=0xffffffff815857b0 expected=0xffffffff815857b0
[nexora-debug] NEXORA_DEBUG_OK
[nexora-debug] PASS: GDB breakpoints verified in 4.0s
```

### Manual interactive GDB session

```bash
# Terminal (WSL)
cd "/mnt/c/Users/Dave/Documents/Projects/NEXORA OS"
make iso

# Prepare per-run Secure Boot vars and a temp rootfs copy for manual use
TMP=/tmp/nexora-manual
rm -rf "$TMP"; mkdir -p "$TMP"
cp build/nexora-rootfs.ext4 "$TMP/rootfs.ext4"
KEYDIR="$HOME/.cache/nexora-os/build/secureboot-keys"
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
  -drive file="$TMP/rootfs.ext4",if=none,id=nexora-root,format=raw,cache=writeback \
  -device virtio-blk-pci,drive=nexora-root \
  -vga std -nic none -cdrom build/nexora.iso -boot d -display none \
  -serial file:/tmp/nexora-manual-serial.log -gdb tcp:127.0.0.1:1234 -S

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

Uses `scripts/run-qemu.sh`: creates Secure Boot OVMF vars with NEXORA keys,
uses `build/nexora.iso`, attaches a persistent runtime rootfs copy at
`~/.cache/nexora-os/build/run-rootfs.ext4` as virtio-blk, and opens a QEMU
window via WSLg if available (serial multiplexed in terminal); otherwise
serial-only. Quit with `Ctrl-A` then `x`.

Environment variables: `NEXORA_DISPLAY` (default `gtk`), `NEXORA_MEM`
(default `2048`), `NEXORA_CPUS` (default `2`), `NEXORA_SERIAL` (default
`mon:stdio`), `NEXORA_ACCEL`, `NEXORA_FRESH=1` (reset runtime rootfs copy),
`NEXORA_ISO_OVERRIDE`.

## 6. Clean

```bash
make clean                 # removes build/ (artifacts/evidence); keeps WSL cache
bash scripts/clean.sh --all # also removes ~/.cache/nexora-os/build
```

`--all` removes the kernel source/cache, kernel objects, development Secure
Boot keys and runtime rootfs copy. The next build regenerates keys and
re-signs the ISO.

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| `missing required command: ...` | Run `sudo bash scripts/setup-wsl.sh` |
| `Secure Boot OVMF firmware not found` | `sudo apt-get install -y ovmf`; `make doctor` should show `OVMF Secure Boot` |
| `Secure Boot key missing: .../db.crt` | Run `make keys` (or `make iso`, which generates keys automatically) |
| Signed ISO shows `Access Denied` under Secure Boot OVMF | OVMF vars were not enrolled with the same db key that signed the image, or the ISO is the unsigned companion; rebuild with `make iso` so keys, vars and signature align |
| Unsigned ISO boots NEXORA under Secure Boot | OVMF variable store did not enable Secure Boot / PK; verify `virt-fw-vars --secure-boot` and use `OVMF_CODE_4M.secboot.fd` |
| `required kernel option ... was not applied` | Fragment requested an option whose dependency is missing; inspect `~/.cache/nexora-os/build/kernel-out/.config` and fix the fragment |
| `kernel tarball checksum mismatch` | Download corrupted or upstream URL changed; the script removes the bad partial file and fails. Do not bypass the checksum |
| `/bin/sh: cd: can't cd to .../NEXORA` | Spaces in repo path break some Kbuild helpers; `scripts/build-kernel.sh` runs kernel make from the space-free cache directory |
| Boot report says `secure-boot=unknown` or `lockdown=unavailable` | System manager failed to mount securityfs/efivarfs at `/run/nexora/{security,efivars}` on a non-UEFI or misconfigured firmware; check `/run/nexora` mount errors in serial log |
| Boot report says `boot-count=1` on second boot | Rootfs copy was not reused between boots or was mounted read-only; the test intentionally copies once and attaches the same writable file for both boots |
| `nexora-init: ERROR: cannot read /etc/nexora/services.conf` | Root filesystem image was not built from `rootfs/`/`system/` or `/dev/vda` is not the NEXORA rootfs; rebuild `make rootfs iso` |
| Test fails with `QEMU exited early` | Inspect `build/artifacts/m2-qemu-boot*.log` and serial logs; check Secure Boot vars, ISO signing and rootfs image |
| `gdb ... timed out waiting for breakpoints` | Check `m2-debug-serial.log` / `m2-debug-qemu.log`; ensure KASLR is off and signed kernel was loaded (Secure Boot works) |
| Blank framebuffer screenshot | Ensure `CONFIG_FB_EFI=y`, `CONFIG_FRAMEBUFFER_CONSOLE=y`, `-vga std` in use, and monitor screendump succeeded (test retries up to 3 times) |

## Verification environment

- Host: Windows with WSL2, Ubuntu 24.04 LTS (Noble), kernel
  `6.18.58.1-microsoft-standard-WSL2`, 8 CPUs.
- Kernel build: upstream Linux `6.18.70`, GCC 13.3.0 (Ubuntu
  13.3.0-6ubuntu2~24.04.2), binutils 2.42.
- Secure Boot OVMF pflash firmware
  (`/usr/share/OVMF/OVMF_CODE_4M.secboot.fd` + `OVMF_VARS_4M.fd`), NEXORA
  development PK/KEK/db enrolled via `virt-fw-vars 24.1.1`.
- QEMU `q35`, 2048 MB RAM, 2 vCPU, `-vga std`, `-nic none`, TCG
  (`/dev/kvm` not accessible to the `dave` user).
- All results are from emulated QEMU/OVMF; physical hardware was not tested
  in Phase 2.

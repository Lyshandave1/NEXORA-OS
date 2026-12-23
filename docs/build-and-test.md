# Building and testing NEXORA OS (Phase 1)

All Phase 1 commands are designed for an Ubuntu 24.04 WSL2 distribution on
Windows. The repository can live on the Windows drive (paths with spaces are
supported); kernel source and object files are cached inside the WSL ext4
filesystem at `~/.cache/nexora-os/build`.

The WSL distribution is build/test tooling only. Nothing from the Ubuntu
rootfs is copied into the ISO; the image contains only the pinned upstream
Linux kernel, its embedded NEXORA initramfs, and the generated boot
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
`dosfstools`, `mtools`, `xorriso`, `ovmf`, `qemu-system-x86`,
`qemu-system-gui`, `qemu-utils`, `ca-certificates`.

`make doctor` checks every required command, locates OVMF firmware, prints
the cache/output locations, and reports whether `/dev/kvm` is accessible.

Expected tail of `make doctor`:

```
Environment summary:
  kernel : Linux 6.18.58.1-microsoft-standard-WSL2 x86_64 GNU/Linux
  distro : ubuntu 24.04
  CPUs   : 8
  cache  : /home/<user>/.cache/nexora-os/build
  output : /mnt/c/.../NEXORA OS/build
  KVM    : available (faster QEMU tests)   # or: not available (TCG)

Phase 1 build environment: OK
```

### KVM (optional)

If `/dev/kvm` exists but your user is not in the `kvm` group, QEMU falls back
to TCG software emulation. The tests pass either way (about 5 s boot test and
4 s debug test in TCG on the verification machine). To try KVM:

```bash
sudo usermod -aG kvm "$USER"
# from Windows:
wsl --terminate Ubuntu-24.04
# reopen the distro and rerun `make doctor`
```

## 2. Build

```bash
make kernel
```

This performs:

1. `scripts/fetch-kernel.sh` - downloads
   `https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.70.tar.xz`
   (~148 MB) if not cached, verifies its SHA-256 against
   `kernel/source.lock`, and extracts it to
   `~/.cache/nexora-os/build/src/linux-6.18.70`.
2. `scripts/build-init.sh` - compiles `init/nexora_init.c` with GCC
   (`-ffreestanding -nostdlib -static ...`), audits the ELF for undefined
   symbols / dynamic loader, stages `rootfs/` with normalized permissions and
   writes `~/.cache/nexora-os/build/initramfs.cpio`.
3. `scripts/build-kernel.sh` - applies the tracked config
   `kernel/config/nexora-x86_64.config` (or derives one from the fragment if
   no tracked config exists), sets `CONFIG_INITRAMFS_SOURCE` to the cache
   cpio path, runs `olddefconfig`, checks required options, builds `bzImage`
   and copies artifacts to `build/kernel/`:
   - `bzImage` (~2.7 MB) and `bzImage.sha256`
   - `System.map`
   - `vmlinux` (unstripped ELF for GDB)
   - `config` (normalized copy)

First full build: about 3 minutes on 8 cores. Incremental rebuilds after
changing init/rootfs: a few seconds.

### Updating the kernel configuration

- Edit the seed fragment: `kernel/config/nexora-x86_64.fragment`.
- Delete or move the tracked resolved config, then regenerate it:

```bash
mv kernel/config/nexora-x86_64.config /tmp/nexora-config.old
NEXORA_WRITE_CONFIG=1 make kernel
```

`scripts/build-kernel.sh` then runs `allnoconfig` with
`KCONFIG_ALLCONFIG=<fragment>`, `olddefconfig`, checks the required options
(including `CONFIG_MODULES=n`, `CONFIG_STACKPROTECTOR_STRONG=y`,
`CONFIG_HARDENED_USERCOPY=y`, `CONFIG_FORTIFY_SOURCE=y`, `CONFIG_SECURITY=y`,
`CONFIG_SECURITY_DMESG_RESTRICT=y`, `CONFIG_SECURITY_YAMA=y`,
`CONFIG_CPU_MITIGATIONS=y`, `CONFIG_STRICT_KERNEL_RWX=y`, `CONFIG_DEVMEM=n`),
builds, and writes the normalized resolved config back to
`kernel/config/nexora-x86_64.config` with `CONFIG_INITRAMFS_SOURCE=""`.

If an option is silently dropped due to a missing dependency, the build stops
with `ERROR: required kernel option CONFIG_... was not applied` - fix the
fragment rather than ignoring it.

Note: when the tracked config exists, the build always uses it; the fragment
is only a seed for regeneration. Keep both in sync by always regenerating
from the fragment as above.

## 3. Build the ISO

```bash
make iso
```

This requires the kernel artifacts and produces:

- `build/nexora.iso` (~33 MB) and `build/nexora.iso.sha256`
- an internal 32 MB FAT16 EFI image `boot/efi.img` containing
  `EFI/BOOT/BOOTX64.EFI` (the kernel `bzImage`), referenced as an El Torito
  no-emulation UEFI boot image.

`make test`, `make debug` and `make run` depend on `iso`, so they rebuild the
kernel if invoked directly. Kernel builds embed a build timestamp, so each
rebuild produces a different `bzImage`/ISO hash even with unchanged sources.

## 4. Automated boot test

```bash
make test
```

Runs `tests/qemu_boot_test.py`:

- QEMU `q35`, 2048 MB RAM, 2 vCPU, OVMF pflash firmware (or combined OVMF
  BIOS image if pflash pairs are unavailable), `-vga std`, `-nic none`,
  read-only CD-ROM, `-display none`, serial to a log file, QEMU monitor on a
  Unix socket.
- Accelerator: KVM if `/dev/kvm` is readable/writable, otherwise
  `tcg,thread=multi -cpu max`. Override with `NEXORA_ACCEL=kvm|tcg`.
- Waits (default 150 s, `NEXORA_TEST_TIMEOUT`) for `NEXORA SYSTEM READY` on
  serial, then asserts the banner lines:
  - `NEXORA OS`
  - `Independent Linux-based Operating System`
  - `Kernel: Linux 6.18.70 x86_64`
  - `Init: nexora-init (PID 1)`
  - `NEXORA SYSTEM READY`
- Fails on kernel panic signatures (`Kernel panic`, `not syncing`,
  `Failed to execute /init`, `Initramfs unpacking failed`,
  `end Kernel panic`).
- Captures the framebuffer via the QEMU monitor `screendump` command (PPM),
  converts it to PNG, and requires at least 100 non-black and 100 bright
  pixels so a blank screen fails the test.

Evidence written to `build/artifacts/`:

| File | Content |
| --- | --- |
| `m1-serial.log` | Raw serial console output |
| `m1-boot.png` | Framebuffer screenshot at `NEXORA SYSTEM READY` |
| `m1-boot-test.json` | Pass/fail, timings, serial checks, framebuffer stats, ISO SHA-256 |
| `m1-qemu.log` | QEMU stderr/stdout |

Verified result on 2026-12-23:

```
[nexora-test] Booting nexora.iso with OVMF (pflash), 2048 MB RAM, 2 vCPU
[nexora-test]   NEXORA OS
[nexora-test]   Independent Linux-based Operating System
[nexora-test]   Starting NEXORA userspace...
[nexora-test]   Kernel: Linux 6.18.70 x86_64
[nexora-test]   Init: nexora-init (PID 1)
[nexora-test]   NEXORA SYSTEM READY
[nexora-test] Framebuffer: 1280x800, nonblack pixels=4073, bright pixels=4073
[nexora-test] PASS: M1 boot verified in 5.0s
```

Useful environment overrides: `NEXORA_TEST_MEM` (default 2048),
`NEXORA_TEST_TIMEOUT` (default 150), `NEXORA_ACCEL`, `NEXORA_ARTIFACT_DIR`
(default `<repo>/build`), `NEXORA_BUILD_DIR` (default
`~/.cache/nexora-os/build`).

## 5. GDB debug verification

```bash
make debug
```

Runs `tests/qemu_debug_test.py`:

1. Reads the expected symbol addresses for `start_kernel` and `kernel_init`
   from `build/kernel/System.map`.
2. Starts QEMU with the same machine/firmware/display options as the boot
   test, plus `-gdb tcp:127.0.0.1:<free port>` and `-S` (virtual CPU paused at
   reset).
3. Runs GDB in batch mode with `build/kernel/vmlinux` loaded, connects to the
   gdbstub, sets a hardware breakpoint on `start_kernel`, continues, records
   `$rip`, then deletes it, sets a hardware breakpoint on `kernel_init`,
   continues, records `$rip`, and detaches.
4. Requires both breakpoints to be hit at the expected addresses and requires
   `NEXORA_DEBUG_OK` in GDB output.
5. Fails if `CONFIG_RANDOMIZE_BASE=y` (KASLR would invalidate fixed
   addresses) or if `vmlinux`/`System.map` are missing.

Hardware breakpoints are used because the CPU starts in firmware/reset state
before kernel page tables exist; a hardware execution breakpoint uses the
CPU debug registers and fires once the kernel reaches that address.

Evidence written to `build/artifacts/`:

- `m1-debug-gdb.log` - GDB transcript
- `m1-debug-serial.log` - serial output captured during the session
- `m1-debug-test.json` - expected/observed addresses and pass/fail
- `m1-debug-qemu.log` - QEMU output

Verified result:

```
[nexora-debug] symbol start_kernel = 0xffffffff81a088e0
[nexora-debug] symbol kernel_init = 0xffffffff8150f9b0
[nexora-debug] Thread 1 hit Breakpoint 1, 0xffffffff81a088e0 in start_kernel ()
[nexora-debug] NEXORA_BREAK start_kernel rip=0xffffffff81a088e0 expected=0xffffffff81a088e0
[nexora-debug] Thread 1 hit Breakpoint 2, 0xffffffff8150f9b0 in kernel_init ()
[nexora-debug] NEXORA_BREAK kernel_init rip=0xffffffff8150f9b0 expected=0xffffffff8150f9b0
[nexora-debug] NEXORA_DEBUG_OK
[nexora-debug] PASS: GDB breakpoints verified in 3.8s
```

Symbol addresses change when the kernel configuration/code changes; the test
always derives them from the current `System.map`.

### Manual interactive GDB session

Use this when you want to step through the kernel yourself:

```bash
# Terminal 1 (WSL)
cp /usr/share/OVMF/OVMF_VARS_4M.fd /tmp/NEXORA_VARS.fd
qemu-system-x86_64 -machine q35 -accel tcg,thread=multi -cpu max \
  -m 2048 -smp 2 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -drive if=pflash,format=raw,file=/tmp/NEXORA_VARS.fd \
  -vga std -nic none -cdrom build/nexora.iso -boot d -display none \
  -serial file:/tmp/nexora-serial.log -gdb tcp:127.0.0.1:1234 -S

# Terminal 2 (WSL)
gdb -q build/kernel/vmlinux
(gdb) target remote 127.0.0.1:1234
(gdb) hbreak start_kernel
(gdb) continue
(gdb) info registers rip
(gdb) detach
(gdb) quit
```

The Phase 1 kernel has no DWARF debug info (`CONFIG_DEBUG_INFO` unset), so
GDB resolves symbols and function names but not source lines or locals. For
line-level debugging, enable `CONFIG_DEBUG_INFO_DWARF5=y` and
`CONFIG_DEBUG_INFO=y` (or `CONFIG_DEBUG_INFO_NONE=n`) in the config; the
kernel will be larger and build slower.

## 6. Interactive QEMU boot

```bash
make run
```

Uses `scripts/run-qemu.sh`. With a graphical display (WSLg) it opens a QEMU
window and multiplexes the serial console into the terminal; without a
display it falls back to serial-only. Quit with `Ctrl-A` then `x`.

Environment variables: `NEXORA_DISPLAY` (default `gtk`), `NEXORA_MEM`
(default `2048`), `NEXORA_CPUS` (default `2`), `NEXORA_SERIAL` (default
`mon:stdio`), `NEXORA_ACCEL`.

## 7. Clean

```bash
make clean            # removes build/ (artifacts + QEMU evidence); keeps WSL cache
bash scripts/clean.sh --all   # also removes ~/.cache/nexora-os/build
```

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| `missing required command: qemu-system-x86_64` (etc.) | Run `sudo bash scripts/setup-wsl.sh` |
| `OVMF firmware not found` | `sudo apt-get install -y ovmf`; re-run `make doctor` |
| `KVM: not available` | Normal on many WSL setups; tests run under TCG. Optional: add user to `kvm` group and restart WSL |
| `required kernel option ... was not applied` | Fragment requested an option whose dependency is missing; inspect `~/.cache/nexora-os/build/kernel-out/.config` and fix `kernel/config/nexora-x86_64.fragment` |
| `kernel tarball checksum mismatch` | Download was corrupted or upstream URL changed; the script removes the bad partial file and returns non-zero. Do not bypass the checksum |
| `/bin/sh: cd: can't cd to .../NEXORA` | Caused by spaces in the repo path in some Kbuild helpers; `scripts/build-kernel.sh` invokes kernel make from the space-free cache directory to avoid this |
| `gdb ... timed out waiting for breakpoints` | Check the serial log and QEMU log in `build/artifacts/`; make sure the kernel was built without KASLR and `vmlinux` is present |
| QEMU test fails with blank framebuffer | Ensure `CONFIG_FB_EFI=y` and `CONFIG_FRAMEBUFFER_CONSOLE=y` in the tracked config and that `-vga std` is in use |

## Verification environment

- Host: Windows with WSL2, Ubuntu 24.04 LTS (Noble), kernel
  `6.18.58.1-microsoft-standard-WSL2`, 8 CPUs.
- Kernel build: upstream Linux `6.18.70`, GCC 13.3.0 (Ubuntu
  13.3.0-6ubuntu2~24.04.2), binutils 2.42.
- QEMU with OVMF pflash firmware (`/usr/share/OVMF/OVMF_CODE_4M.fd` +
  `OVMF_VARS_4M.fd`), `q35`, 2048 MB RAM, 2 vCPU, `-vga std`.
- All results are from emulated QEMU/OVMF; physical hardware was not tested
  in Phase 1.

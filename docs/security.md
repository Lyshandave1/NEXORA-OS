# Security requirements and status

Security is a hard requirement for NEXORA OS. This page records the product
requirements and honestly separates what Phase 1 (M1) actually implements
from what is planned for later phases.

## Product requirements

- Signed boot / signed kernel image (UKI-style unified image with signature
  verification)
- Secure Boot support
- Full-disk encryption with dm-crypt/LUKS2 and Argon2id key derivation
- Argon2id password authentication
- Application sandboxing
- Signed atomic updates
- Default-deny networking
- No telemetry
- No custom cryptography (only standard, vetted kernel/userland primitives
  and libraries)

## Status by requirement

| Requirement | Phase 1 (M1) status | Planned direction |
| --- | --- | --- |
| Signed boot / UKI | **Not implemented.** OVMF loads `EFI/BOOT/BOOTX64.EFI` (the Linux EFI stub bzImage) directly from the El Torito image with no signature check | Later phase: assemble a signed unified kernel image (kernel + initramfs + command line) and verify signatures in the boot chain |
| Secure Boot | **Not implemented.** Tested with OVMF firmware but without Secure Boot enforcement or enrolled NEXORA keys | Later phase: support Microsoft UEFI CA / custom NEXORA key enrollment, sign the boot image, enable lockdown when appropriate |
| Full-disk encryption | **Not applicable yet.** Phase 1 has no persistent disk or root filesystem | Later phase: dm-crypt/LUKS2 root with Argon2id; standard kernel crypto only |
| Argon2id authentication | **Not implemented.** No login exists in Phase 1 | Later phase: NEXORA auth service using a vetted Argon2id library |
| Application sandboxing | **Not implemented.** No applications run in Phase 1 | Later phase: per-app isolation (namespaces, seccomp, Landlock/other LSM, filesystem/network policy) |
| Signed atomic updates | **Not implemented.** ISO is built locally and not self-updating | Later phase: signed update metadata/images with atomic A/B-style switching and rollback |
| Default-deny networking | **Kernel has no network stack enabled** (`CONFIG_NET` is unset via `allnoconfig`) and QEMU runs with `-nic none` | Later phase: enable required network drivers/firewall while enforcing default-deny policy for apps and services |
| No telemetry | **Satisfied trivially.** No telemetry code, no network code, no service exists | Maintain as a permanent invariant |
| No custom cryptography | **Satisfied.** Phase 1 contains no crypto implementation at all | Maintain: use Linux kernel crypto and established libraries, never home-grown algorithms |

## Phase 1 baseline hardening (implemented)

Even though Phase 1 is a minimal bring-up image, the resolved kernel config
(`kernel/config/nexora-x86_64.config`) enables a baseline:

- No loadable kernel modules (`CONFIG_MODULES` unset) - the image is one
  built-in kernel with no module loading surface.
- `CONFIG_STRICT_KERNEL_RWX=y` - kernel text is read-only and non-executable
  data is enforced where the kernel can.
- `CONFIG_CPU_MITIGATIONS=y` - CPU vulnerability mitigations enabled.
- `CONFIG_STACKPROTECTOR_STRONG=y` - stack canary in kernel functions.
- `CONFIG_HARDENED_USERCOPY=y`, `CONFIG_FORTIFY_SOURCE=y`,
  `CONFIG_INIT_ON_ALLOC_DEFAULT_ON=y`.
- `CONFIG_SECURITY=y`, `CONFIG_SECURITY_DMESG_RESTRICT=y`,
  `CONFIG_SECURITY_YAMA=y` - LSM framework, restricted kernel log access,
  ptrace scope restrictions.
- `CONFIG_DEVMEM` unset - no `/dev/mem` device.
- Built-in command line is fixed (`CONFIG_CMDLINE_OVERRIDE=y`), so firmware
  cannot inject a different kernel command line in Phase 1.
- Minimal attack surface: no network stack, no filesystem drivers beyond
  devtmpfs/proc/sysfs/tmpfs/initramfs, no sound/graphics stacks beyond the
  EFI framebuffer, no userland services or shells.
- The init is statically linked, freestanding, audited for undefined symbols
  and dynamic loader at build time, and runs as PID 1 with no exec/shell
  capability. The initramfs is assembled with root:root ownership and
  normalized file permissions.
- Build inputs: kernel tarball SHA-256 is checked against `kernel/source.lock`
  on every fetch; no external rootfs or distro packages enter the image.

## Explicit gaps and non-claims

- The Phase 1 image is **not secure-boot verified** and should not be
  presented as a security-hardened release. It is a boot milestone.
- Boot tests use OVMF without Secure Boot keys; the qemu debug/test harness
  uses no network (`-nic none`).
- `CONFIG_RANDOMIZE_BASE` (KASLR) is intentionally unset in Phase 1 so GDB
  breakpoints are deterministic; this must be revisited before any release.
- `CONFIG_SECURITY_LOCKDOWN_LSM`, `CONFIG_SECURITY_LANDLOCK` and
  `CONFIG_STATIC_USERMODEHELPER` are not enabled yet.
- Kernel tarball verification currently checks a pinned SHA-256 from
  `kernel/source.lock`; GPG verification of kernel.org signatures is a
  recommended future build hardening step.
- Kernel builds are not yet bit-for-bit reproducible (build timestamp is
  embedded). Reproducible builds are a prerequisite for strong update/boot
  attestations and are planned before signed updates.

## Security-relevant defaults in tests and scripts

- `scripts/setup-wsl.sh` installs host-only tooling; it does not configure
  any network service and no build script opens listening ports except QEMU's
  gdbstub bound to `127.0.0.1` with a randomly chosen port during
  `make debug`.
- `make run` and the tests use `-nic none`.
- The build scripts use `set -euo pipefail` (`scripts/lib.sh`) and fail on
  checksum errors or dropped kernel options.

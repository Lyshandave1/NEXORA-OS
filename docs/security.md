# Security requirements and status

Security is a hard requirement for NEXORA OS. This page records the product
requirements and honestly separates what Phase 2 (M2) and Phase 3 (M3)
actually implement from what is deferred to later phases.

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

| Requirement | Current status (Phase 3 / M3) | Planned direction |
| --- | --- | --- |
| Signed boot / UKI | **Partial.** The pinned Linux 6.18.70 EFI stub image (with fixed built-in command line and embedded stage 1 initramfs) is signed with the NEXORA development `db` key using `sbsign` and verified with `sbverify` at build time. This is not yet a separately structured PE/COFF UKI with distinct cmdline/initrd/signature sections | Later phase: full UKI assembly, production key custody, recovery/rollback boot policy |
| Secure Boot | **Partial (verified in QEMU/OVMF).** OVMF Secure Boot firmware gets a per-run variable store enrolling NEXORA development PK/KEK/db; the signed ISO boots and reports `secure-boot=1`, while the unsigned companion ISO is rejected with `Access Denied`. No production key custody, MOK/Microsoft UEFI CA enrollment, installer key enrollment or dbx lifecycle exists yet | Later phase: production enrollment flow and hardware validation |
| Full-disk encryption | **Not implemented (deferred).** The persistent root filesystem is still an unencrypted 64 MB ext4 image. Host verification tooling has no `cryptsetup` (apt access blocked), so the LUKS2 unlock flow was not implemented or verified in M3 | Later phase: dm-crypt/LUKS2 root with Argon2id (standard kernel crypto only), implemented and tested with real tooling |
| Argon2id authentication | **Implemented and verified (QEMU).** Freestanding `/sbin/nexora-login` verifies PHC Argon2id strings from `/etc/nexora/users.conf` (0600, root-owned) using the pinned upstream `phc-winner-argon2` reference `20190702` linked into the binary. Defaults `m=16384 KiB, t=2, p=1`, 16-byte salt, 32-byte tag, `$argon2id$v=19$...`; wrong password rejected, correct accepted, no echo on serial; gid/uid drop before shell | Installer-enrolled per-machine credentials, production account management, idle lock/re-auth policy |
| Application sandboxing | **Foundation implemented and verified (QEMU).** `/usr/bin/nexora-sandbox [--ro PATH]... [--rw PATH]... -- /abs/program` applies a Landlock filesystem ruleset (verified Landlock ABI 7: allowed fixture readable, non-granted fixture read returns `EACCES`) then stacks a seccomp-BPF deny list (network, module, mount, ptrace, namespace, BPF, io_uring, ...) with `PR_SET_NO_NEW_PRIVS`; fails closed if setup fails. Verified for root and uid 1000 | Phase 4: per-application policy profiles, IPC/broker mediation, resource limits, integration with app runtime |
| Signed atomic updates | **Not implemented.** `.nxp` packages are integrity-protected with unsigned BLAKE2b-256 digests; no signatures, no A/B update mechanism | Phase 4: signed update metadata/images with atomic A/B-style switching and rollback |
| Default-deny networking | **Implemented as runtime policy + minimal kernel surface.** Kernel enables `CONFIG_NET=y` and `CONFIG_INET=y` only because Linux 6.18 seccomp-BPF filtering and the network core build depend on them; IPv6, UNIX, PACKET, NETDEVICES, NIC drivers and `VIRTIO_NET` are disabled and QEMU uses `-nic none`. PID 1 installs an inherited seccomp-BPF filter denying socket/io_uring syscalls before spawning any service; unsandboxed and sandboxed probes receive `EPERM` | Keep default-deny as the invariant when real network support is added in a later phase; per-service/app allowlists only |
| No telemetry | **Satisfied.** No telemetry code, no network-enabled services; all sockets are denied by inherited seccomp and no network devices exist | Maintain as a permanent invariant |
| No custom cryptography | **Satisfied.** NEXORA implements no cryptography. Standard primitives only: upstream Linux, pinned PHC Argon2 reference (Argon2id + BLAKE2b), OpenSSL for development keys, `sbsign`/`sbverify`, OVMF, kernel Landlock/seccomp | Maintain: never home-grown algorithms |

## Phase 3 security baseline (implemented)

- **Argon2id authentication (`system/auth/nexora_login.c`).** Uses the pinned
  PHC reference implementation (`third_party/argon2.lock`, SHA-256 verified on
  fetch) compiled freestanding; no libc, no host crypto library. Compares the
  computed tag to the decoded PHC tag with a length-checked loop and wipes the
  password/account buffers. The login service is started by PID 1 from the
  root-owned `/etc/nexora/services.conf` and restarted if it exits.
- **Development accounts only.** `/etc/nexora/users.conf` is generated at
  image build time by `nexora-passwd` and contains `root` (uid 0, gid 0,
  `/root`, password `nexora-dev`) and `nexora` (uid 1000, gid 1000,
  `/home/nexora`, password `nexora-user`) with fixed development salts. These
  are **development credentials**, documented here so they are not mistaken
  for secrets; production enrollment is deferred to the installer. The file is
  root-owned mode 0600, and the unprivileged account cannot read it (verified).
- **Password input handling.** The tty echo flag is cleared before printing
  the `Password: ` prompt and restored afterwards; passwords are never echoed to
  the serial console (asserted by the M3 test). A wrong password logs
  `NEXORA-AUTH: login failed user=...` and throttles before re-prompting.
- **Privilege separation.** After authentication `nexora-login` drops gid then
  uid (`setgid`/`setuid`) before exec'ing `/usr/bin/nexora-sh`; the root
  account gets uid/gid 0 and `/root`, the unprivileged account uid/gid 1000
  and `/home/nexora` (owned 1000:1000). Package installation checks effective
  uid 0; non-root install fails with `install requires root (uid=1000)`
  (verified).
- **Application sandbox (`system/sandbox/nexora_sandbox.c`).**
  - Landlock ruleset handles ABI-appropriate filesystem rights (ABI 1-7) and
    only grants `--ro` (execute/read file, read dir) or `--rw` paths; no rules
    means no filesystem access beyond what is granted.
  - seccomp-BPF filter (shared builder `system/include/nexora_seccomp.h`)
    denies socket/network, module loading, mount/umount, reboot, kexec, keyctl,
    user namespaces, ptrace, perf, setns, process_vm_*, bpf, userfaultfd and
    io_uring syscalls with `EPERM`, after verifying audit architecture; other
    syscalls allowed. `PR_SET_NO_NEW_PRIVS` is set before filter install.
  - Any Landlock/seccomp setup failure exits before executing the target.
- **Default-deny network policy (PID 1).** Before spawning any service, PID 1
  sets `PR_SET_NO_NEW_PRIVS` and installs a seccomp-BPF filter denying all
  socket-related syscalls and io_uring (41-55, 288, 299, 307, 425-427) with
  `EPERM`. The filter is inherited across fork/exec and cannot be removed;
  `nexora-sandbox` stacks its own filter on top. Defense in depth: no NIC
  drivers, no `VIRTIO_NET`, no IPv6/UNIX/PACKET protocol families, no
  NETDEVICES, and QEMU runs with `-nic none`. `CONFIG_NET`/`CONFIG_INET` are
  present solely as kernel build dependencies for seccomp-BPF/the network core;
  they do not expose a usable network stack (no protocol families beyond the
  minimal IPv4 core, no devices).
- **Package integrity (`system/pkg/nexora_pkg.c`).** `.nxp` files carry a
  deterministic header (magic `NXPKG1\n\0`, lengths, file count, payload
  length, reserved=0) and a BLAKE2b-256 digest computed with the upstream
  BLAKE2b code from the pinned Argon2 tree. `nexora-pkg verify` checks the
  file bounds, lengths, entry bounds and digest; `install` additionally
  requires root, allows only `/usr/...` and `/etc/nexora/...` paths with no
  `..`/control/backslash components, writes via temp+rename with requested
  modes and records installs in `/var/lib/nexora/packages.db` idempotently.
  Packages are **not signed** and the DB is not authenticated yet.
- **Freestanding audited userspace.** All Phase 3 binaries are compiled with
  `-ffreestanding -nostdlib -static -no-pie -fno-pie -fno-stack-protector
  -fno-builtin -mno-red-zone`; scripts audit each ELF for no dynamic loader
  and no undefined symbols. No host libc or distribution libraries enter the
  image. Argon2/BLAKE2b objects come from the pinned upstream source tree.
- **Kernel baseline additions.** `CONFIG_SECCOMP=y`,
  `CONFIG_SECCOMP_FILTER=y`, `CONFIG_SECURITY_LANDLOCK=y`; `CONFIG_NET=y` +
  `CONFIG_INET=y` with IPv6/MPTCP/UNIX/PACKET/NETDEVICES/NIC drivers off, as
  described above. Existing Phase 2 hardening (forced integrity lockdown, no
  modules, no `/dev/mem`, strict RWX, CPU mitigations, stack protector,
  hardened usercopy, FORTIFY, init-on-alloc, Yama, fixed cmdline, KASLR off)
  is unchanged.
- **Build/input integrity.** Linux tarball and Argon2 tarball SHA-256 are
  verified on fetch against their lock files; kernel config checks fail on
  dropped required options; rootfs is staged only from NEXORA files and
  binaries with normalized ownership/modes and verified by `e2fsck`.

## Explicit gaps and non-claims

- Phase 3 is a **development milestone, not a security-hardened release**.
- **FDE (dm-crypt/LUKS2 + Argon2id) is not implemented**; the ext4 root
  filesystem is stored unencrypted in the ISO and on the attached virtio-blk
  disk. This was deferred because the verification host has no `cryptsetup`
  tooling and apt access was blocked; it is not claimed as done.
- **No installer/partitioning** exists; the root filesystem is a 64 MB image
  embedded in the ISO (and attached as a separate QEMU disk). There is no
  single-disk USB image, no installer-time key/credential enrollment and no
  recovery flow.
- **Development credentials and salts** are fixed and public in this
  repository/build output; they are for QEMU verification only.
- **`.nxp` packages and the package DB are not signed**; BLAKE2b-256 provides
  integrity checking only. Signed atomic updates are deferred to Phase 4.
- **Sandbox is a policy foundation, not a complete app sandbox**: Landlock +
  seccomp deny direct filesystem/network/kernel surfaces, but there is no
  application IPC broker, resource limiting, multi-process policy, or GUI
  integration yet. Landlock protects filesystem access only for enforced
  subjects; privileged root processes can still do many things outside these
  syscall denials.
- **Development Secure Boot keys** are cached in WSL and enrolled into a
  per-run OVMF variable store; no production key custody (HSM/offline
  signing), no MOK/Microsoft UEFI CA path, no dbx revocation handling.
- **Secure Boot/sandbox/auth validation is QEMU/OVMF only**, not physical
  hardware.
- **Not a full UKI**: the signed object is the kernel EFI stub with embedded
  initramfs and fixed built-in cmdline.
- **KASLR is intentionally unset** (`CONFIG_RANDOMIZE_BASE` unset) so GDB
  breakpoint addresses are deterministic; revisit before release.
- **GPG verification of kernel.org or Argon2 release signatures is not
  performed**; pinned SHA-256 hashes in lock files are the trust anchors.
  Reproducible builds are not achieved overall (kernel build timestamps change
  kernel/ISO hashes); only `.nxp` packages are deterministic.
- **No read-only root, no measured boot/TPM, no audit/log persistence**;
  `CONFIG_STATIC_USERMODEHELPER` is not enabled yet.
- **No network stack is exposed**; default-deny networking is enforced by
  inherited seccomp filters plus absence of NIC drivers/protocol families, not
  by a configurable firewall. The minimal `CONFIG_NET`/`CONFIG_INET` core is
  present only as a build dependency.
- QEMU debug test opens a gdbstub on `127.0.0.1` with a randomly chosen port
  for the duration of the debug run; all QEMU test/run invocations use
  `-nic none`.

## Security-relevant defaults in tests and scripts

- `scripts/setup-wsl.sh` installs host-only tooling (`sbsigntool`, `openssl`,
  `fakeroot`, `e2fsprogs`, QEMU, OVMF, etc.); nothing from the host rootfs is
  copied into images. Argon2 source is fetched only by
  `scripts/fetch-argon2.sh` into the WSL cache and SHA-256 verified.
- The unsigned ISO (`build/nexora-unsigned.iso`) exists solely for the
  Secure Boot negative test and must never be presented as the NEXORA OS
  release image.
- `make run` and tests use `-nic none`; the only network-like endpoint is
  QEMU's `-gdb tcp:127.0.0.1:<random port>` in `make debug` and manual GDB.
- Build scripts use `set -euo pipefail` (`scripts/lib.sh`) and fail on
  checksum errors, ELF audit failures, dropped kernel options or `e2fsck`
  errors. The M3 test asserts passwords are absent from the serial transcript
  and fails on unexpected panic/error text.

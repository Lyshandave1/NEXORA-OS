# Security requirements and status

Security is a hard requirement for NEXORA OS. This page records the product
requirements and honestly separates what is implemented and verified in QEMU
(Phases 1–6A plus 6B/7/8/10 baselines) from what remains deferred for physical
hardware or production release.

> **2026-12-25 security additions (verified in QEMU):**
> - **Phase 6A install-time credential enrollment:** `nexora-install` generates
>   a fresh random 16-byte salt via `getrandom`, hashes the enrolled user's
>   password with Argon2id (self-verified before writing `users.conf` mode
>   `0600`), and removes fixed development credentials (`root`/`nexora-dev`,
>   `nexora`/`nexora-user`) from the installed disk (verified in `qemu_m6a_test.py`).
> - **Phase 7 connectivity policy:** Ethernet drivers and `nexora-net` add
>   interface discovery, airplane mode, Root CA trust store anchor, and
>   persistent per-app policy metadata while PID 1's inherited seccomp-BPF
>   filter keeps default-deny networking enforced (`EPERM` verified by `nexora-probe`).
> - **Phase 10 anti-rollback & release hardening:** `nexora-update` rejects
>   replays/downgrades of older or equal update versions (`anti-rollback rejected`
>   verified in `qemu_m6b_m10_test.py`); kernel builds support deterministic
>   timestamps (`KBUILD_BUILD_TIMESTAMP`) and optional `NEXORA_RELEASE=1` KASLR.
> - **Still deferred:** FDE/LUKS2, production Secure Boot/update HSM key custody,
>   full PE/COFF UKI, A/B slots, physical-hardware security validation, and
>   Phase 9 Brave sandbox/runtime isolation.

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

| Requirement | Current status (Phase 5 / M5) | Planned direction |
| --- | --- | --- |
| Signed boot / UKI | **Partial.** The pinned Linux 6.18.70 EFI stub image (with fixed built-in command line and embedded stage 1 initramfs) is signed with the NEXORA development `db` key using `sbsign` and verified with `sbverify` at build time. This is not yet a separately structured PE/COFF UKI with distinct cmdline/initrd/signature sections | Later phase: full UKI assembly, production key custody, recovery/rollback boot policy |
| Secure Boot | **Partial (verified in QEMU/OVMF).** OVMF Secure Boot firmware gets a per-run variable store enrolling NEXORA development PK/KEK/db; the signed ISO boots and reports `secure-boot=1`, while the unsigned companion ISO is rejected with `Access Denied`. No production key custody, MOK/Microsoft UEFI CA enrollment, installer key enrollment or dbx lifecycle exists yet | Later phase: production enrollment flow and hardware validation |
| Full-disk encryption | **Not implemented (deferred).** The persistent root filesystem is still an unencrypted 64 MB ext4 image. Host verification tooling has no `cryptsetup` (apt access blocked) and the kernel config does not enable dm-crypt/LUKS2, so the LUKS2 unlock flow was not implemented or verified | Later phase: dm-crypt/LUKS2 root with Argon2id (standard kernel crypto only), implemented and tested with real tooling |
| Argon2id authentication | **Implemented and verified (QEMU).** Freestanding `/sbin/nexora-login` verifies PHC Argon2id strings from `/etc/nexora/users.conf` (0600, root-owned) using the pinned upstream `phc-winner-argon2` reference `20190702` linked into the binary. Defaults `m=16384 KiB, t=2, p=1`, 16-byte salt, 32-byte tag, `$argon2id$v=19$...`; wrong password rejected, correct accepted, no echo on serial; gid/uid drop before shell. Phase 5 adds a graphical login screen on `/dev/fb0` (selected by root-owned `/etc/nexora/session.conf`), with the framebuffer passed as fd 3 to the uid 1000 desktop | Installer-enrolled per-machine credentials, production account management, idle lock/re-auth policy |
| Application sandboxing | **Implemented with per-app profiles and verified (QEMU).** `/usr/bin/nexora-sandbox` applies Landlock (ABI 7) + stacked seccomp-BPF to arbitrary commands. `/usr/bin/nexora-app` reads root-owned `/etc/nexora/apps/<app>.conf` (`name`, `exec`, repeatable `ro`/`rw`, `~/` expanded to `HOME`), creates `rw` directories, applies Landlock + seccomp deny list with `PR_SET_NO_NEW_PRIVS`, fails closed (exit 126) before exec, and then execs the app. Sample SDK app `welcome` verified as root and uid 1000: policy applied, message readable, `users.conf` read denied (`EACCES`), socket denied (`EPERM`), per-user state written | Later: IPC/broker mediation, resource limits, richer profile policy and GUI integration |
| Signed atomic updates | **Implemented with rollback and verified (QEMU).** `NXPKG2` packages carry a 64-byte Ed25519 (RFC 8032) signature prefix over the deterministic package body plus BLAKE2b-256 payload digest; `NXUPD1` bundles carry an Ed25519 signature over embedded signed packages. Guest verification uses pinned TweetNaCl `20140427` + pinned upstream BLAKE2b. Root-only `/usr/bin/nexora-update apply` verifies everything, backs up all targets + writes a journal, then atomically writes package store copies, payload files, package DB and version state; failures roll back; `rollback` restores previous files and removes new ones; tampered bundle/package rejected before changes | Later: production key custody/revocation, A/B system slots, boot-failure auto-revert, anti-rollback/freshness metadata, network delivery, production channel signing |
| Default-deny networking | **Implemented as runtime policy + minimal kernel surface.** Kernel enables `CONFIG_NET=y` and `CONFIG_INET=y` only because Linux 6.18 seccomp-BPF filtering and the network core build depend on them; IPv6, UNIX, PACKET, NETDEVICES, NIC drivers and `VIRTIO_NET` are disabled and QEMU uses `-nic none`. PID 1 installs an inherited seccomp-BPF filter denying socket/io_uring syscalls before spawning any service; unsandboxed, sandboxed and app-runtime processes receive `EPERM` | Keep default-deny as the invariant when real network support is added in a later phase; per-service/app allowlists only |
| No telemetry | **Satisfied.** No telemetry code, no network-enabled services; all sockets are denied by inherited seccomp and no network devices exist | Maintain as a permanent invariant |
| No custom cryptography | **Satisfied.** NEXORA implements no cryptography. Standard primitives only: upstream Linux, pinned PHC Argon2 reference (Argon2id + BLAKE2b), pinned TweetNaCl (Ed25519 verification), OpenSSL for development signing/host verification, `sbsign`/`sbverify`, OVMF, kernel Landlock/seccomp | Maintain: never home-grown algorithms |

## Security baseline (implemented through Phase 5)

- **Signed packages (`NXPKG2`, `system/include/nexora_pkgfmt.h`,
  `system/pkg/nexora_pkg.c`).** Package blob = 64-byte Ed25519 signature
  followed by a deterministic body: 60-byte header (`NXPKG2\n\0`, lengths,
  reserved=0, file count, payload length, BLAKE2b-256 payload digest),
  name/version/arch, then sorted payload entries. `nexora-pkg verify` verifies
  the signature against `/etc/nexora/update.pub` using pinned TweetNaCl
  `crypto_sign_open`, then parses bounds and checks the payload digest with the
  pinned upstream BLAKE2b implementation. `install` is euid-0 only, only
  accepts safe absolute paths under `/usr/...` or `/etc/nexora/...` with no
  `..`/control/backslash components, writes files atomically (temp+rename)
  with the package's modes, creates directories, and records installs
  idempotently in `/var/lib/nexora/packages.db`. Tampered fixtures fail with
  `NEXORA-PKG: verify failed ... reason=signature` (verified in QEMU).
- **Signed update bundles (`NXUPD1`, `scripts/nxp_format.py`,
  `system/update/nexora_update.c`).** Bundle = 64-byte Ed25519 signature over
  a deterministic body: magic `NXUPD1\n\0`, version length/reserved/package
  count, version string, then package entries sorted by filename (filename +
  complete signed package). `nexora-update apply <file.nxu>` (euid 0 only):
  1. Verifies the bundle signature with `/etc/nexora/update.pub`; any failure
     prints `NEXORA-UPDATE: error: signature verification failed` and exits
     without touching the system.
  2. Parses structure/bounds, requires each filename to equal
     `<package-name>-<package-version>.nxp`, verifies every embedded package's
     Ed25519 signature and BLAKE2b-256 digest, and requires every target path
     to be safe (absolute, no control/backslash/`..`), unique and within the
     action limits.
  3. Plans actions: copy each signed `.nxp` to `/var/lib/nexora/packages/`,
     write each package payload file, append new `name version digest` entries
     to `/var/lib/nexora/packages.db`, and write
     `/var/lib/nexora/updates/state` (`version=<version>`). Duplicate DB
     entries for already-recorded package versions are skipped.
  4. Before modifying targets, reads all existing target files, writes
     backups into `/var/lib/nexora/updates/txn/backups/<slot>` (0600) and
     writes `/var/lib/nexora/updates/txn/journal` (0600, lines
     `<existed> <mode> <slot> <path>`).
  5. Atomically writes all planned files, syncs, and prints
     `NEXORA-UPDATE: applied version=... packages=... files=... rollback=available`.
     If any write fails, it automatically runs rollback.
  6. `rollback` (euid 0 only) reads the journal, restores existing files from
     backups with original modes, deletes targets that did not exist before,
     removes the transaction artifacts and prints
     `NEXORA-UPDATE: rolled back files=N`. `status` reports active version,
     pending transaction, or no active update.
  QEMU verified: tampered bundle rejected with no changes; valid 1.1 bundle
  applied (`2 packages`, `6 files`); rollback restored 1.0 files/DB, removed
  1.1 store packages/changelog/state; non-root apply/rollback rejected
  (`requires root (uid=1000)`).
- **Per-application sandbox profiles (`system/apps/nexora_app.c`,
  `system/include/nexora_landlock.h`).** Root-owned
  `/etc/nexora/apps/<app>.conf` lines: `name=<app>` (must match requested
  app), `exec=<absolute path>`, repeatable `ro=<path>` (execute/read file,
  read dir) and `rw=<path>` (read/write/create/truncate/etc. as handled by
  Landlock ABI); a leading `~/` expands to `HOME`; the exec path gets an
  automatic read/execute grant if not covered; `rw` directories are created
  before confinement. Then Landlock and the shared seccomp-BPF deny list
  (network, module, mount, reboot/kexec, keyctl, namespaces, ptrace, perf,
  bpf, userfaultfd, io_uring) are applied with `PR_SET_NO_NEW_PRIVS`; any
  setup failure exits 126 before executing the app. The launcher logs
  `NEXORA-APP: policy applied app=... landlock_abi=... seccomp=1 ro=... rw=...`.
  The app inherits PID 1's default-deny network seccomp filter in addition to
  the per-app filter.
- **NEXORA SDK (`tools/nexora-sdk/`).** `build_app.py` compiles a freestanding
  app with the same no-libc/no-dynamic-loader flags, audits `nm -u`/ELF64/no
  `INTERP`, generates the profile from manifest `ro`/`rw`, embeds app version
  as `NEXORA_APP_VERSION`, and packages binary/profile/data via the signed
  `build-packages.py`. `build-app.sh` wraps this using the development update
  key. Sample app `welcome` (`applications/welcome/`) verifies its own
  sandbox: reads `/usr/share/nexora/apps/welcome/message.txt`, expects
  `/etc/nexora/users.conf` open to fail with `EACCES`, expects
  `socket(AF_INET)` to fail with `EPERM`, and atomically writes
  `~/.local/share/welcome/state.txt`; it reports
  `denied=ok socket=blocked state=written` (verified for root and uid 1000).
- **Development update signing key.** Ed25519 key generated once in the WSL
  cache (`~/.cache/nexora-os/build/update-keys/update.key`, mode 0600) via
  `scripts/build-update-keys.sh`; private key is never committed or copied
  into the ISO. The public key is staged at `/etc/nexora/update.pub`.
  Signing at build time uses OpenSSL 3 Ed25519 (deterministic RFC 8032), and
  guest verification uses pinned TweetNaCl; host tests independently verify
  with OpenSSL. This is a **development key**, not production custody.
- **Argon2id authentication (`system/auth/nexora_login.c`).** Uses the pinned
  PHC reference implementation (`third_party/argon2.lock`, SHA-256 verified on
  fetch) compiled freestanding; no libc, no host crypto library. Compares the
  computed tag to the decoded PHC tag with a length-checked loop and wipes the
  password/account buffers. The login service is started by PID 1 from the
  root-owned `/etc/nexora/services.conf` and restarted if it exits. Phase 5
  adds a graphical login screen on `/dev/fb0` selected by the root-owned
  `/etc/nexora/session.conf`: the login process opens the framebuffer while
  root, renders each auth stage, then drops gid/uid and execs the uid 1000
  desktop with only the framebuffer fd inherited as fd 3; the unprivileged
  desktop never opens `/dev/fb0`. Wrong passwords are rejected with a rendered
  error frame and never echoed on serial; `NEXORA-AUTH: login ok ...` records
  `session=desktop|shell`. The M5 test asserts passwords are absent from its
  serial transcript and JSON evidence.
- **Development accounts only.** `/etc/nexora/users.conf` is generated at
  image build time by `nexora-passwd` and contains `root` (uid 0, gid 0,
  `/root`, password `nexora-dev`) and `nexora` (uid 1000, gid 1000,
  `/home/nexora`, password `nexora-user`) with fixed development salts. These
  are **development credentials**, documented here so they are not mistaken
  for secrets; production enrollment is deferred to the installer. The file is
  root-owned mode 0600, and the unprivileged account cannot read it (verified).
- **Password input handling.** The tty echo flag is cleared before printing
  the `Password: ` prompt and restored afterwards; passwords are never echoed to
  the serial console (asserted by the M3/M4/M5 tests). A wrong password logs
  `NEXORA-AUTH: login failed user=...` and throttles before re-prompting. The
  graphical login path uses the same prompts/echo handling and renders only the
  auth stage, not the password.
- **Privilege separation.** After authentication `nexora-login` drops gid then
  uid (`setgid`/`setuid`) before exec'ing `/usr/bin/nexora-sh` (or
  `/usr/bin/nexora-desktop` for the desktop session, with the root-opened
  framebuffer passed as fd 3 via cleared `FD_CLOEXEC`); the root account gets
  uid/gid 0 and `/root`, the unprivileged account uid/gid 1000 and
  `/home/nexora` (owned 1000:1000). Package installation and update
  apply/rollback check effective uid 0; non-root attempts fail with
  `install requires root (uid=1000)` / `apply requires root (uid=1000)`
  (verified). The Phase 5 desktop runs as uid 1000 and uses only the inherited
  framebuffer fd; `/dev/fb0` is not granted to the unprivileged account.
- **Shared sandbox helpers.** `system/include/nexora_landlock.h` handles
  Landlock ABI negotiation (ABI 1-7 rights), ruleset creation, per-path
  `ro`/`rw` rules and `landlock_restrict_self`; `system/include/nexora_seccomp.h`
  builds and installs the seccomp-BPF deny list. `nexora-sandbox`,
  `nexora-app`, `nexora-probe` and PID 1 use the same deny-list/network
  policy definitions.
- **Default-deny network policy (PID 1).** Before spawning any service, PID 1
  sets `PR_SET_NO_NEW_PRIVS` and installs a seccomp-BPF filter denying all
  socket-related syscalls and io_uring (41-55, 288, 299, 307, 425-427) with
  `EPERM`. The filter is inherited across fork/exec and cannot be removed;
  `nexora-app`/`nexora-sandbox` stack their own filters on top. Defense in
  depth: no NIC drivers, no `VIRTIO_NET`, no IPv6/UNIX/PACKET protocol
  families, no NETDEVICES, and QEMU runs with `-nic none`.
- **Freestanding audited userspace.** All Phase 3/4/5 binaries (including
  splash/desktop and the software renderer) are compiled with
  `-ffreestanding -nostdlib -static -no-pie -fno-pie -fno-stack-protector
  -fno-builtin -mno-red-zone`; scripts audit each ELF for no dynamic loader
  and no undefined symbols. No host libc or distribution libraries enter the
  image. Argon2/BLAKE2b objects come from the pinned upstream source tree and
  TweetNaCl from the pinned upstream source; unused TweetNaCl keypair/random
  code is dropped with `-Wl,--gc-sections`.
- **Kernel baseline additions.** `CONFIG_SECCOMP=y`,
  `CONFIG_SECCOMP_FILTER=y`, `CONFIG_SECURITY_LANDLOCK=y`; `CONFIG_NET=y` +
  `CONFIG_INET=y` with IPv6/MPTCP/UNIX/PACKET/NETDEVICES/NIC drivers off, as
  described above. Phase 5 enables `CONFIG_FB_DEVICE=y` (alongside
  `CONFIG_FB_EFI=y`/`CONFIG_SYSFB=y`) so `/dev/fb0` exists for the root-run
  splash/login; no DRM/KMS, input/evdev or GPU drivers are enabled. Existing
  Phase 2 hardening (forced integrity lockdown, no
  modules, no `/dev/mem`, strict RWX, CPU mitigations, stack protector,
  hardened usercopy, FORTIFY, init-on-alloc, Yama, fixed cmdline, KASLR off)
  is unchanged.
- **Build/input integrity.** Linux, Argon2 and TweetNaCl source files are
  SHA-256 verified on fetch against their lock files; kernel config checks
  fail on dropped required options; rootfs is staged only from NEXORA files
  and binaries with normalized ownership/modes and verified by `e2fsck`; the
  private Ed25519 key stays in the WSL cache.

## Explicit gaps and non-claims

- Phase 5 is a **development milestone, not a security-hardened release**.
- **No production Secure Boot key custody**: physical laptops will not trust
  the development db key; production enrollment/MOK/dbx lifecycle is deferred
  and needed before real-hardware deployment.
- **Physical-hardware and peripheral security is unvalidated:** NEXORA OS runs
  only under QEMU/OVMF. No USB, SATA/AHCI, NVMe, MMC, PCIe device assignment,
  GPU/DRM, ACPI power/thermal, audio or Wi-Fi/Bluetooth drivers are enabled;
  `CONFIG_MODULES` is unset. USB ports do not work in this phase, and there is
  no installer or production Secure Boot key enrollment for physical laptops.
  Adding these drivers later (roadmap Phase 6A installer/first-boot sign-in
  then Phase 6B physical hardware) expands the kernel attack surface and
  requires firmware/licensing review for optional Wi-Fi/GPU firmware; per-model
  physical testing is required before claiming support. There is no 100%
  compatibility guarantee across laptop brands/ports, and install-time account
  setup/credential enrollment (Phase 6A) is not implemented yet.
- **Desktop input and GUI app sandboxing are not production-ready**: the
  graphical desktop is driven by line-oriented serial commands (no
  keyboard/mouse/evdev stack), built-in apps are in-process compositor views
  rather than externally sandboxed GUI processes, and no GPU/DRM acceleration
  exists. Desktop idle-memory/render benchmarks are from QEMU/OVMF TCG only,
  not physical hardware.
- **No browser or third-party software is installed; Brave is only the planned
  target browser (roadmap Phase 7, not started).** A Chromium-based browser
  would substantially expand the attack surface and requires a dedicated
  Landlock/seccomp sandbox profile, explicit per-app network permission while
  preserving default-deny system networking, telemetry-off/background-service
  review, signed package/update provenance, and license review (Brave,
  Chromium and bundled components). Input/audio/GPU or software-rendering
  prerequisites and the 2 GB RAM/ISO-size budgets must also be validated. No
  browsing, network-isolation or browser-update security claim is made for
  Phase 5.
- **Settings/Appearance, Wi-Fi and Bluetooth are not implemented (roadmap
  Phases 8/9).** The Phase 5 Settings view is read-only and only teal/violet
  theme switching exists; there is no persistent settings service, accessibility
  or account-management UI. There is no Wi-Fi/Bluetooth/Ethernet driver,
  firmware, network manager, WPA2/WPA3 supplicant or connectivity UI. Phase 8/9
  security requirements: explicit user-initiated connections, default-deny
  firewall with per-app network permissions, no background telemetry, restricted
  storage of Wi-Fi/Bluetooth pairing secrets with no plaintext logging,
  upstream audited WPA cryptography (no custom crypto), firmware/license
  provenance review, and no wireless scanning/radio activity when disabled.
  No connectivity or settings-security claim is made until tested.
- **FDE (dm-crypt/LUKS2 + Argon2id) is not implemented**; the ext4 root
  filesystem is stored unencrypted in the ISO and on the attached virtio-blk
  disk. This was deferred because the verification host has no `cryptsetup`
  tooling and apt access was blocked; it is not claimed as done.
- **No installer/partitioning** exists; the root filesystem is a 64 MB image
  embedded in the ISO (and attached as a separate QEMU disk). There is no
  single-disk USB image, no installer-time key/credential enrollment and no
  recovery flow.
- **Development credentials, salts and update signing key** are fixed/public
  development fixtures in the repository/build output/cache; they are for QEMU
  verification only. The public key `/etc/nexora/update.pub` is not tied to
  Secure Boot measurement/TPM, and there is no production key custody, key
  rotation, revocation or signing-service isolation.
- **Update transaction limits:** `nexora-update` is an explicit signed
  atomic apply/rollback over the single persistent rootfs, not an A/B system
  image switch. There is no automatic rollback on boot failure, no
  bootloader/EFI recovery slot, no network update delivery, and no
  anti-rollback/freshness protection (an older valid signed bundle can be
  replayed by root). Crash recovery relies on the journal being present for a
  later explicit `rollback`; it is not a tested power-loss filesystem
  transaction. The package database is not itself separately signed (the
  packages it references are signed; the DB is restored from backups during
  rollback).
- **Package install is per-file atomic, not a full transaction**; a failure
  during `nexora-pkg install` can leave partially written files (the signed
  package and digest are still verified; `nexora-update` is the transactional
  install path).
- **Development Secure Boot keys** are cached in WSL and enrolled into a
  per-run OVMF variable store; no production key custody (HSM/offline
  signing), no MOK/Microsoft UEFI CA path, no dbx revocation handling.
- **Secure Boot/sandbox/auth/update validation is QEMU/OVMF only**, not
  physical hardware.
- **Not a full UKI**: the signed object is the kernel EFI stub with embedded
  initramfs and fixed built-in cmdline.
- **KASLR is intentionally unset** (`CONFIG_RANDOMIZE_BASE` unset) so GDB
  breakpoint addresses are deterministic; revisit before release.
- **GPG verification of kernel.org, Argon2 or TweetNaCl release signatures is
  not performed**; pinned SHA-256 hashes in lock files are the trust anchors.
  Reproducible builds are not achieved overall (kernel build timestamps change
  kernel/ISO hashes); `.nxp`/`.nxu` artifacts are deterministic for a given
  development signing key.
- **No read-only root, no measured boot/TPM, no audit/log persistence**;
  `CONFIG_STATIC_USERMODEHELPER` is not enabled yet.
- **Sandbox is filesystem/syscall confinement, not a complete app security
  model**: Landlock grants only profile paths and seccomp denies listed
  syscalls, but there is no IPC broker, resource limiting, multi-process
  policy, GUI integration, or policy preventing a process from using
  allowed filesystem paths in unintended ways. Privileged root processes can
  still do many things outside these syscall denials.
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
  copied into images. Argon2 and TweetNaCl sources are fetched only by
  `scripts/fetch-argon2.sh` / `scripts/fetch-tweetnacl.sh` into the WSL cache
  and SHA-256 verified.
- The unsigned ISO (`build/nexora-unsigned.iso`) exists solely for the
  Secure Boot negative test and must never be presented as the NEXORA OS
  release image.
- `make run` and tests use `-nic none`; the only network-like endpoint is
  QEMU's `-gdb tcp:127.0.0.1:<random port>` in `make debug` and manual GDB.
- Build scripts use `set -euo pipefail` (`scripts/lib.sh`) and fail on
  checksum errors, ELF audit failures, dropped kernel options or `e2fsck`
  errors. The M3/M4 QEMU tests assert passwords are absent from the serial
  transcript and fail on unexpected panic/error text; M4 also asserts
  tampered packages/bundles are rejected and rolled-back 1.1 artifacts are
  absent. The M5 desktop test asserts passwords are absent from the serial
  transcript and JSON evidence, checks teal/violet accent pixels and
  pixel-identical login screens, and fails on `NEXORA-GUI: error` or
  `NEXORA-DESKTOP: error` markers.
- Hardware drivers and physical-laptop support are **not** part of the Phase 5
  test evidence: QEMU tests use emulated virtio-blk, VGA/EDID and serial only.
  No USB, SATA/NVMe, input/evdev, ACPI battery/power, GPU/DRM, audio or Wi-Fi
  driver is enabled; roadmap Phase 6A covers the installer/first-boot sign-in
  flow (QEMU first), and Phase 6B covers hardware enablement and per-model
  physical validation without a 100% all-laptop guarantee. No browser,
  Brave/Chromium or network/browser test exists in Phase 5; the Brave browser
  target is planned for Phase 7 and is not yet installed or security-validated.
  No functional Settings/Appearance UI or Wi-Fi/Bluetooth stack/UI exists in
  Phase 5 (roadmap Phases 8/9); no settings or connectivity security claim is
  made yet.

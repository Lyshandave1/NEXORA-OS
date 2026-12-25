# tests/

Phase 2/3/4/5 automated verification:

- `package_test.py` (`make test-package`, first step of `make test`) - host
  reproducibility/signature test for the deterministic signed `.nxp` package
  format: builds `nexora-hello-1.0.nxp` twice in isolated directories,
  requires byte-identical package and manifest output matching
  `build/packages/`, verifies the 64-byte Ed25519 signature prefix against the
  development update public key, validates the `NXPKG2` header, BLAKE2b-256
  payload digest and sorted entries, and confirms payload/signature tampering
  is detected. Evidence: `build/artifacts/m4-package-test.json`.
- `update_test.py` (`make test-update`, part of `make test`) - host
  reproducibility/signature test for the signed `NXUPD1` update bundle:
  builds the SDK app 1.1 package, `nexora-hello-1.1.nxp` and
  `nexora-update-1.1.nxu` twice, requires deterministic output matching
  `build/updates/`, verifies the bundle Ed25519 signature and every embedded
  package signature/digest/filename, and confirms tampered bundle/package and
  wrong-key verification are rejected. Evidence:
  `build/artifacts/m4-update-test.json`.
- `qemu_boot_test.py` (part of `make test`) - boots the signed
  `build/nexora.iso` under QEMU/OVMF with Secure Boot enabled and NEXORA
  development PK/KEK/db enrolled, with a private copy of the default
  `build/nexora-rootfs.ext4` attached as virtio-blk. Verifies the signed boot,
  stage 1 switch-root, system manager banner, boot report (Secure Boot=1,
  lockdown=integrity, ext4 root, boot-count=1), splash/desktop boot path,
  heartbeat daemon startup, supervision restart probe, framebuffer screenshot
  (non-blank PNG of the graphical login), then a second boot of the same root
  filesystem reporting boot-count=2, and finally that the unsigned companion
  ISO is rejected by OVMF Secure Boot. Evidence goes to `build/artifacts/`
  with `m2-` prefixes.
- `qemu_userland_test.py` (`make test-userland`, part of `make test`) - boots
  the signed ISO under Secure Boot OVMF with the `build/nexora-rootfs-shell.ext4`
  variant and drives the QEMU serial console over a Unix socket: Argon2id
  wrong/correct logins for `root` and `nexora` without password echo, shell
  built-ins/external commands, privilege separation (`users.conf` denied,
  package install root-only), signed `nexora-pkg` verify/install/list/
  idempotence and extracted payload reads, unsandboxed and Landlock+seccomp
  sandboxed `nexora-probe`, and login daemon restart after shell exit. Evidence:
  `build/artifacts/m3-userland-serial.log`, `m3-userland-test.json`,
  `m3-qemu.log`.
- `qemu_m4_test.py` (`make test-m4`, part of `make test`) - boots the signed
  ISO under Secure Boot OVMF with the shell-session rootfs variant and drives
  the serial console: signed package verify for hello/welcome 1.0 and tampered
  rejection, installs, `nexora-app run welcome` as root and uid 1000, tampered
  update bundle rejection, signed update 1.1 apply, verification of updated
  files/DB/state/app, rollback, root-only apply/rollback, and unprivileged
  welcome state write. Evidence: `build/artifacts/m4-qemu-test.json`,
  `m4-userland-serial.log`, `m4-qemu.log`.
- `qemu_m5_test.py` (`make test-m5`, part of `make test`) - boots the signed
  ISO with a private copy of the default desktop rootfs under Secure Boot OVMF,
  VGA EDID 1280x720, 2048 MB RAM, 2 vCPU, `-nic none`, serial and monitor
  Unix sockets. Verifies the software-rendered splash, graphical login stages,
  wrong-password rejection without echo, correct uid 1000 desktop login via
  inherited fd 3, built-in app views (Welcome/Files/Terminal/Settings/About),
  window close, teal-to-violet theme switch, unknown command handling, quit,
  login service restart and pixel-identical second login screen. Captures 11
  PNG screenshots (`m5-*.png`) and checks 1280x720 shape, non-black/bright
  pixels, sampled colours, distinct frame hashes, accent pixels, idle memory
  <= 512 MB, render timing <= 1000 ms and ISO <= 2 GB. Evidence:
  `build/artifacts/m5-desktop-test.json`, `m5-desktop-serial.log`,
  `m5-qemu.log`.
- `qemu_debug_test.py` (`make debug`) - starts the signed ISO under Secure
  Boot OVMF paused with a gdbstub and the shell-session rootfs variant,
  connects GDB with `build/kernel/vmlinux`, sets hardware breakpoints on
  `start_kernel` and `kernel_init`, and verifies the hit addresses against
  `build/kernel/System.map`.

Run from the repository root inside WSL2 after `make iso` (the make targets
build dependencies automatically). See `docs/build-and-test.md` for options,
development credentials and evidence file descriptions.

All automated tests run on **QEMU/OVMF emulated hardware only**. There are no
physical-laptop, USB-port, internal-storage (SATA/NVMe/MMC), ACPI power,
GPU/DRM, audio or Wi-Fi tests yet because those drivers are not enabled;
Phase 5 does not claim 100% compatibility across laptop brands or ports.
Hardware enablement and a per-model laptop test matrix are planned in
`docs/roadmap.md` Phase 6B, after the Phase 6A installer/first-boot sign-in
flow (disk install, reboot, sign-in, persistence) is accepted in QEMU. The
physical-hardware target is to test that installed-OS flow on real laptops;
no 100% compatibility across all laptop brands/ports is claimed.

There are no browser or Brave tests in Phase 5 (no browser is installed). The
planned target browser is **Brave** (roadmap Phase 7, not started); browser
launch/render/network/sandbox/signed-update acceptance tests are required
there before any browser claim is made.

There are no functional Settings/Appearance tests (roadmap Phase 8) or
Wi-Fi/Bluetooth/network tests (roadmap Phase 9) yet; the Phase 5 image only
has a read-only Settings view and teal/violet theme toggle, with no wireless/
network drivers, firmware, stack or UI. Phase 8/9 acceptance tests are
required before any settings/connectivity claim is made.

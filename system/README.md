# system/ - NEXORA system manager and freestanding services (Phase 2)

This directory contains NEXORA-owned, libc-free userspace code that runs on
the persistent root filesystem after the initramfs stage 1 switch-root.

- `include/nexora_user.h` - shared header-only freestanding runtime: raw
  Linux x86_64 system calls, string/memory helpers, file I/O, mounting,
  process management and text console output. No host libc is linked.
- `manager/nexora_init.c` - the NEXORA system manager (PID 1 after
  switch-root). It mounts runtime tmpfs filesystems, mounts `securityfs` and
  `efivarfs` for Secure Boot/lockdown reporting, reads
  `/etc/nexora/services.conf`, runs oneshot services to completion, starts
  and supervises daemon services, restarts daemons that exit, prints the
  NEXORA text-mode banner and then reaps children forever.
- `services/nexora_boot_report.c` - oneshot service; increments the persistent
  boot counter in `/var/lib/nexora/boot-count` and reports kernel, root
  filesystem, Secure Boot and lockdown state to the serial/framebuffer
  consoles.
- `services/nexora_heartbeat.c` - daemon service; writes a heartbeat tick
  file under `/run/nexora` every second.
- `services/nexora_restart_probe.c` - daemon supervision probe; exits once
  after its first start so the manager must reap and restart it, then runs
  as a stable daemon on the second attempt.

All binaries are compiled statically as ELF64 with `-ffreestanding -nostdlib
-fno-pie -mno-red-zone`, audited by `scripts/build-system.sh` for no dynamic
loader and no undefined symbols, and installed into the ext4 root image by
`scripts/build-rootfs.sh`.

Still planned for later phases: Argon2id authentication, FDE/storage unlock,
package management, signed atomic updates, default-deny network policy and
application sandboxing. The Phase 2 services do not open any network sockets
and the kernel has no network stack enabled.

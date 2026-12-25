# boot/ - NEXORA boot chain (Phase 2 status)

The Phase 2 boot chain is currently implemented by the build scripts rather
than a separate source tree:

- `kernel/source.lock` pins upstream Linux 6.18.70 (SHA-256 verified).
- The kernel EFI stub image (`bzImage` with embedded NEXORA stage 1
  initramfs and fixed built-in command line) is the only boot executable;
  there is no third-party bootloader.
- `scripts/build-keys.sh` / `ensure_secureboot_keys` generate the NEXORA
  development PK, KEK and db key set in the WSL cache.
- `scripts/build-iso.sh` signs the kernel EFI image with the NEXORA db key
  using `sbsign`, verifies it with `sbverify`, and places it as
  `EFI/BOOT/BOOTX64.EFI` in the El Torito FAT16 UEFI image. It also builds an
  unsigned companion ISO used only for the Secure Boot negative test.
- QEMU/OVMF Secure Boot variable stores are created per run with
  `virt-fw-vars`, enrolling the NEXORA PK/KEK/db and enabling Secure Boot.

Still planned for later phases: a fully structured PE/COFF unified kernel
image with separate command line/initramfs/signature sections, production key
custody and enrollment (including MOK/Microsoft UEFI CA options), installer
key enrollment, USB boot/installer image, and physical-hardware validation.
Development keys are for test images only. Current Secure Boot verification is
QEMU/OVMF only; physical laptops do not trust these development keys.
Hardware enablement (USB xHCI/EHCI/UHCI + HID + mass storage, SATA/AHCI, NVMe,
MMC, PCIe, evdev input, ACPI power, display/GPU and optional audio/Wi-Fi) plus
real-disk installation and a per-model laptop test matrix are planned as
roadmap Phase 6B after Phase 6A installer/first-boot sign-in; Phase 5 has no
USB/storage/input drivers, no disk installer and does not claim 100%
compatibility across all laptop brands or ports. The physical-hardware goal is
a real UEFI USB boot → install to internal disk → reboot → splash → sign-in →
desktop flow tested on named laptop models.

No browser is shipped in the Phase 5 boot image. **Brave is the planned target
browser** (roadmap Phase 7, not installed); it is Chromium-based third-party
software and needs runtime/sandbox/signing/provenance work before it can be
added to a NEXORA image. Functional Settings/Appearance and Wi-Fi/Bluetooth/
networking UI are also not boot components in Phase 5; they are planned for
roadmap Phases 8/9 after the required hardware enablement.

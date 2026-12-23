#!/usr/bin/env bash
# Build the Phase 1 UEFI-bootable NEXORA OS ISO.
# The ISO contains the dedicated NEXORA build cache only through its public
# artifacts: the pinned Linux kernel (as a UEFI executable) plus its embedded
# NEXORA initramfs. No host rootfs, WSL userland or distro files are included.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command xorriso
require_command mkfs.fat
require_command mmd
require_command mcopy
require_command truncate

kernel_image="$ARTIFACT_DIR/kernel/bzImage"
[[ -s "$kernel_image" ]] || die "kernel image missing: $kernel_image (run: make kernel)"

efi_image="$BUILD_DIR/nexora-efi.img"
iso_stage="$NEXORA_ISO_STAGE"
iso_tmp="$NEXORA_ISO.tmp"

kernel_bytes="$(stat -c %s -- "$kernel_image")"
kernel_mb=$(( (kernel_bytes + 1048575) / 1048576 ))
efi_size_mb=$(( kernel_mb + 24 ))
if (( efi_size_mb < 32 )); then
    efi_size_mb=32
fi

log "Creating ${efi_size_mb} MB FAT16 UEFI boot image"
rm -f -- "$efi_image"
mkfs.fat -C -F 16 -n NEXORA_EFI -s 4 -- "$efi_image" "$((efi_size_mb * 1024))" >/dev/null
mmd -i "$efi_image" ::/EFI ::/EFI/BOOT
mcopy -i "$efi_image" -- "$kernel_image" ::/EFI/BOOT/BOOTX64.EFI

rm -rf -- "$iso_stage"
mkdir -p -- "$iso_stage/boot"
cp -- "$efi_image" "$iso_stage/boot/efi.img"
cat >"$iso_stage/NEXORA.txt" <<'EOF'
NEXORA OS - Phase 1 development image
Independent Linux-based Operating System

This is a Phase 1 (M1) bring-up ISO. It boots the pinned upstream Linux
kernel through its built-in UEFI stub, starts the NEXORA-owned initramfs
and prints the NEXORA startup banner on the framebuffer and serial console.
It is not the final NEXORA OS installer or desktop.
EOF

mkdir -p "$ARTIFACT_DIR"
rm -f -- "$iso_tmp"

log "Building UEFI bootable ISO"
xorriso -as mkisofs \
    -quiet \
    -R -J \
    -V "NEXORA_OS" \
    -e boot/efi.img \
    -no-emul-boot \
    -isohybrid-gpt-basdat \
    -o "$iso_tmp" \
    "$iso_stage"

mv -- "$iso_tmp" "$NEXORA_ISO"
sha256sum -- "$NEXORA_ISO" >"$NEXORA_ISO.sha256"
log "ISO ready: $(du -h "$NEXORA_ISO" | awk '{print $1}') ($NEXORA_ISO)"
log "ISO sha256: $(cut -d' ' -f1 "$NEXORA_ISO.sha256")"

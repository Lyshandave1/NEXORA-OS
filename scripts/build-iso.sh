#!/usr/bin/env bash
# Build the Phase 3 MAWAX OS UEFI-bootable ISO.
#
# The ISO carries:
#   - a FAT16 El Torito UEFI boot image whose EFI/BOOT/BOOTX64.EFI is the
#     pinned Linux kernel EFI stub signed with the MAWAX development db key
#     (build/mawax.iso, Secure Boot ready)
#   - an unsigned companion build/mawax-unsigned.iso used only for negative
#     Secure Boot testing
#   - /mawax/rootfs.ext4, the persistent MAWAX ext4 root filesystem image
#
# No host rootfs, WSL userland or distribution files are included. Only the
# pinned Linux kernel, MAWAX freestanding system binaries/rootfs overlay and
# generated boot data enter the ISO.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command xorriso
require_command mkfs.fat
require_command mmd
require_command mcopy
require_command truncate
require_command install
require_command sbsign
require_command sbverify

kernel_image="$ARTIFACT_DIR/kernel/bzImage"
rootfs_image="$MAWAX_ROOTFS_IMAGE"
[[ -s "$kernel_image" ]] || die "kernel image missing: $kernel_image (run: make kernel)"
[[ -s "$rootfs_image" ]] || die "root filesystem image missing: $rootfs_image (run: make rootfs)"

ensure_secureboot_keys

signed_image="$BUILD_DIR/mawax-bootx64-signed.efi"
log "Signing kernel EFI stub with MAWAX Secure Boot db key"
sbsign --key "$MAWAX_KEY_DIR/db.key" --cert "$MAWAX_KEY_DIR/db.crt" \
    --output "$signed_image" "$kernel_image"
sbverify --cert "$MAWAX_KEY_DIR/db.crt" "$signed_image" >/dev/null \
    || die "sbverify rejected the signed kernel image"

build_efi_image() {
    local source_efi="$1" output="$2" label="$3"
    local source_bytes mb

    source_bytes="$(stat -c %s -- "$source_efi")"
    mb=$(( (source_bytes + 1048575) / 1048576 ))
    mb=$(( mb + 24 ))
    if (( mb < 32 )); then
        mb=32
    fi

    log "Creating ${mb} MB FAT16 UEFI boot image: $label"
    rm -f -- "$output"
    mkfs.fat -C -F 16 -n "$label" -s 4 -- "$output" "$((mb * 1024))" >/dev/null
    mmd -i "$output" ::/EFI ::/EFI/BOOT
    mcopy -i "$output" -- "$source_efi" ::/EFI/BOOT/BOOTX64.EFI
}

efi_signed="$BUILD_DIR/mawax-efi-signed.img"
efi_unsigned="$BUILD_DIR/mawax-efi-unsigned.img"
build_efi_image "$signed_image" "$efi_signed" "MAWAX_EFI"
build_efi_image "$kernel_image" "$efi_unsigned" "MAWAX_UNS"

iso_stage="$MAWAX_ISO_STAGE"
rm -rf -- "$iso_stage"
mkdir -p -- "$iso_stage/boot" "$iso_stage/mawax"
install -m 0644 -- "$rootfs_image" "$iso_stage/mawax/rootfs.ext4"
install -m 0644 -- "$signed_image" "$iso_stage/mawax/BOOTX64.EFI"
cat >"$iso_stage/MAWAX.txt" <<'EOF'
MAWAX OS - Phase 6A development & installer image
Independent Linux-based Operating System

This is a Phase 6A development ISO. It boots a signed pinned Linux 6.18.70
EFI stub image through OVMF Secure Boot into the MAWAX stage 1 initramfs,
supports booting an installed GPT ext4 disk, a raw ext4 test image, or live
from this ISO (/mawax/rootfs.ext4 + /mawax/BOOTX64.EFI), and includes the
freestanding MAWAX installer (mawax-install) for GPT partitioning, FAT32
ESP installation, Argon2id user account enrollment and UEFI boot entry
creation.
EOF

build_iso() {
    local efi_img="$1" output="$2" label="$3" tmp="$4"
    cp -- "$efi_img" "$iso_stage/boot/efi.img"
    rm -f -- "$tmp"
    log "Building UEFI ISO: $output ($label)"
    xorriso -as mkisofs \
        -quiet \
        -R -J \
        -V "$label" \
        -e boot/efi.img \
        -no-emul-boot \
        -isohybrid-gpt-basdat \
        -o "$tmp" \
        "$iso_stage"
    mv -- "$tmp" "$output"
    sha256sum -- "$output" >"$output.sha256"
    log "ISO ready: $(du -h "$output" | awk '{print $1}') ($output)"
    log "ISO sha256: $(cut -d' ' -f1 "$output.sha256")"
}

mkdir -p -- "$ARTIFACT_DIR"
build_iso "$efi_signed" "$MAWAX_ISO" "MAWAX_OS" "$MAWAX_ISO.tmp"
build_iso "$efi_unsigned" "$MAWAX_UNSIGNED_ISO" "MAWAX_OS_UNSIGNED" "$MAWAX_UNSIGNED_ISO.tmp"
log "Signed kernel image verified with sbverify (MAWAX db certificate)"

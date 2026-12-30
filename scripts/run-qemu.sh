#!/usr/bin/env bash
# Boot the MAWAX OS Phase 3 ISO in QEMU with Secure Boot OVMF firmware.
# The window uses WSLg when a display is available; otherwise the serial
# console is shown in the terminal. Quit QEMU with Ctrl-A then x.
#
# Uses a persistent runtime copy of the root filesystem in the WSL cache so
# the MAWAX boot counter increments across interactive boots. Set
# MAWAX_FRESH=1 to reset it from the build artifact. Secure Boot uses a
# generated OVMF variable store with the MAWAX development PK/KEK/db enrolled.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command qemu-system-x86_64

iso="${MAWAX_ISO_OVERRIDE:-$MAWAX_ISO}"
[[ -f "$iso" ]] || die "ISO missing: $iso (run: make iso)"
[[ -s "$MAWAX_ROOTFS_IMAGE" ]] || die "rootfs image missing: $MAWAX_ROOTFS_IMAGE (run: make rootfs)"

ovmf_vars="$BUILD_DIR/ovmf-vars-secureboot-run.fd"
make_secureboot_vars "$ovmf_vars"
ovmf_secboot_qemu_args "$ovmf_vars"

runtime_rootfs="$BUILD_DIR/run-rootfs.ext4"
if [[ "${MAWAX_FRESH:-0}" == "1" || ! -s "$runtime_rootfs" ]]; then
    cp -- "$MAWAX_ROOTFS_IMAGE" "$runtime_rootfs"
    log "Fresh runtime root filesystem: $runtime_rootfs"
fi

if [[ -n "${MAWAX_ACCEL:-}" ]]; then
    accel_args=(-accel "$MAWAX_ACCEL")
    case "$MAWAX_ACCEL" in
        kvm) accel_args+=(-cpu host) ;;
        *)   accel_args+=(-cpu max) ;;
    esac
elif [[ -r /dev/kvm && -w /dev/kvm ]]; then
    accel_args=(-accel kvm -cpu host)
else
    accel_args=(-accel tcg,thread=multi -cpu max)
fi

display="${MAWAX_DISPLAY:-gtk}"
if [[ "$display" != "none" && -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
    log "No graphical display detected (WSLg unavailable); falling back to serial-only QEMU"
    display="none"
fi

memory="${MAWAX_MEM:-2048}"
cpus="${MAWAX_CPUS:-2}"
serial_backend="${MAWAX_SERIAL:-mon:stdio}"

log "Booting MAWAX OS in QEMU (Secure Boot OVMF, display=$display, memory=${memory} MB, cpus=$cpus)"
log "Signed ISO: $iso"
log "Runtime root filesystem: $runtime_rootfs"
log "Quit QEMU with Ctrl-A then x"

exec qemu-system-x86_64 \
    -name "MAWAX OS Phase 3" \
    -machine q35 \
    "${accel_args[@]}" \
    -m "$memory" \
    -smp "$cpus" \
    "${OVMF_SECBOOT_ARGS[@]}" \
    -drive "file=$runtime_rootfs,if=none,id=mawax-root,format=raw,cache=writeback" \
    -device virtio-blk-pci,drive=mawax-root \
    -vga std \
    -nic none \
    -cdrom "$iso" \
    -boot d \
    -display "$display" \
    -serial "$serial_backend"

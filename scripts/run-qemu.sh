#!/usr/bin/env bash
# Boot the NEXORA Phase 1 ISO in QEMU with UEFI firmware (OVMF).
# The window uses WSLg when a display is available; otherwise the serial
# console is shown in the terminal. Quit QEMU with Ctrl-A then x.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command qemu-system-x86_64

iso="${NEXORA_ISO_OVERRIDE:-$NEXORA_ISO}"
[[ -f "$iso" ]] || die "ISO missing: $iso (run: make iso)"
[[ -f "$ARTIFACT_DIR/kernel/bzImage" ]] || die "kernel bzImage missing (run: make kernel)"

ovmf_vars="$BUILD_DIR/ovmf-vars-run.fd"
mkdir -p "$BUILD_DIR"
ovmf_qemu_args "$ovmf_vars"

if [[ -n "${NEXORA_ACCEL:-}" ]]; then
    accel_args=(-accel "$NEXORA_ACCEL")
    case "$NEXORA_ACCEL" in
        kvm) accel_args+=(-cpu host) ;;
        *)   accel_args+=(-cpu max) ;;
    esac
elif [[ -r /dev/kvm && -w /dev/kvm ]]; then
    accel_args=(-accel kvm -cpu host)
else
    accel_args=(-accel tcg,thread=multi -cpu max)
fi

display="${NEXORA_DISPLAY:-gtk}"
if [[ "$display" != "none" && -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
    log "No graphical display detected (WSLg unavailable); falling back to serial-only QEMU"
    display="none"
fi

memory="${NEXORA_MEM:-2048}"
cpus="${NEXORA_CPUS:-2}"
serial_backend="${NEXORA_SERIAL:-mon:stdio}"

log "Booting NEXORA OS in QEMU (display=$display, memory=${memory} MB, cpus=$cpus)"
log "Quit QEMU with Ctrl-A then x"

exec qemu-system-x86_64 \
    -name "NEXORA OS Phase 1" \
    -machine q35 \
    "${accel_args[@]}" \
    -m "$memory" \
    -smp "$cpus" \
    "${OVMF_ARGS[@]}" \
    -vga std \
    -nic none \
    -cdrom "$iso" \
    -boot d \
    -display "$display" \
    -serial "$serial_backend"

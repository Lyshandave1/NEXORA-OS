#!/usr/bin/env bash
# Shared paths and helpers for NEXORA OS build scripts.
# All scripts are safe to run from any current directory.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARTIFACT_DIR="${NEXORA_ARTIFACT_DIR:-$REPO_ROOT/build}"
BUILD_DIR="${NEXORA_BUILD_DIR:-$HOME/.cache/nexora-os/build}"

# shellcheck source=../kernel/source.lock
source "$REPO_ROOT/kernel/source.lock"

NEXORA_KERNEL_DIR="$BUILD_DIR/src/linux-$NEXORA_LINUX_VERSION"
NEXORA_KERNEL_OUT="$BUILD_DIR/kernel-out"
NEXORA_KERNEL_CONFIG="$REPO_ROOT/kernel/config/nexora-x86_64.config"
NEXORA_KERNEL_FRAGMENT="$REPO_ROOT/kernel/config/nexora-x86_64.fragment"
NEXORA_INITRAMFS_STAGE="$BUILD_DIR/initramfs"
NEXORA_INITRAMFS_CPIO="$BUILD_DIR/initramfs.cpio"
NEXORA_ISO_STAGE="$BUILD_DIR/iso"
NEXORA_ISO="$ARTIFACT_DIR/nexora.iso"

log() {
    printf '[nexora] %s\n' "$*" >&2
}

die() {
    printf '[nexora] ERROR: %s\n' "$*" >&2
    exit 1
}

require_command() {
    command -v "$1" >/dev/null 2>&1 || die "missing required command: $1 (run scripts/setup-wsl.sh inside WSL2)"
}

# Locate OVMF firmware. Prints either:
#   pflash:<code-path>:<vars-path>
# or
#   bios:<combined-path>
detect_ovmf() {
    local code vars
    for code in \
        /usr/share/OVMF/OVMF_CODE_4M.fd \
        /usr/share/OVMF/OVMF_CODE.fd \
        /usr/share/ovmf/OVMF_CODE_4M.fd \
        /usr/share/ovmf/OVMF_CODE.fd \
        /usr/share/edk2/x64/OVMF_CODE.4m.fd \
        /usr/share/edk2/x64/OVMF_CODE.fd; do
        case "$code" in
            *OVMF_CODE_4M.fd)  vars="${code%OVMF_CODE_4M.fd}OVMF_VARS_4M.fd" ;;
            *OVMF_CODE.4m.fd)  vars="${code%OVMF_CODE.4m.fd}OVMF_VARS.4m.fd" ;;
            *OVMF_CODE.fd)     vars="${code%OVMF_CODE.fd}OVMF_VARS.fd" ;;
            *) die "cannot infer OVMF vars path for $code" ;;
        esac
        if [[ -f "$code" && -f "$vars" ]]; then
            printf 'pflash:%s:%s\n' "$code" "$vars"
            return 0
        fi
    done

    for code in \
        /usr/share/ovmf/OVMF.fd \
        /usr/share/OVMF/OVMF.fd \
        /usr/share/qemu/OVMF.fd \
        /usr/share/edk2/x64/OVMF.fd; do
        if [[ -f "$code" ]]; then
            printf 'bios:%s\n' "$code"
            return 0
        fi
    done

    return 1
}

# Populate global arrays OVMF_ARGS for QEMU. The caller must keep $BUILD_DIR
# alive and should pass a private vars copy path for writable pflash state.
ovmf_qemu_args() {
    local vars_copy="$1"
    local detected kind a b
    detected="$(detect_ovmf)" || die "OVMF firmware not found; install the 'ovmf' package"
    kind="${detected%%:*}"
    if [[ "$kind" == "pflash" ]]; then
        local rest="${detected#pflash:}"
        a="${rest%%:*}"
        b="${rest#*:}"
        cp -- "$b" "$vars_copy"
        OVMF_ARGS=(
            -drive "if=pflash,format=raw,readonly=on,file=$a"
            -drive "if=pflash,format=raw,file=$vars_copy"
        )
    else
        a="${detected#bios:}"
        OVMF_ARGS=(-bios "$a")
    fi
}

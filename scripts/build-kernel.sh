#!/usr/bin/env bash
# Build the pinned upstream Linux kernel with the MAWAX Phase 1 configuration
# and an embedded initramfs. Output is copied to build/kernel/ in the repo.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command gcc
require_command make
require_command flex
require_command bison
require_command bc
require_command cp

bash "$REPO_ROOT/scripts/fetch-kernel.sh"
bash "$REPO_ROOT/scripts/build-init.sh"

[[ -d "$MAWAX_KERNEL_DIR" ]] || die "kernel source directory missing: $MAWAX_KERNEL_DIR"
[[ -s "$MAWAX_INITRAMFS_CPIO" ]] || die "initramfs missing: $MAWAX_INITRAMFS_CPIO"

mkdir -p "$MAWAX_KERNEL_OUT" "$ARTIFACT_DIR/kernel"

# Run kernel make from the space-free WSL cache directory. Some Kbuild helper
# scripts expand $PWD through the shell, which breaks on spaces in the repo path.
kernel_make() {
    (cd "$BUILD_DIR" && make -C "$MAWAX_KERNEL_DIR" O="$MAWAX_KERNEL_OUT" "$@")
}

config_input="${MAWAX_KERNEL_CONFIG_INPUT:-$MAWAX_KERNEL_CONFIG}"
if [[ -f "$config_input" ]]; then
    log "Applying tracked kernel configuration: $config_input"
    cp -- "$config_input" "$MAWAX_KERNEL_OUT/.config"
    config_origin="tracked"
else
    log "No resolved kernel config yet; deriving one from the fragment"
    cp -- "$MAWAX_KERNEL_FRAGMENT" "$BUILD_DIR/mawax.fragment"
    KCONFIG_ALLCONFIG="$BUILD_DIR/mawax.fragment" kernel_make allnoconfig
    config_origin="fragment"
fi

# Embed the generated initramfs path in the build-tree .config only.
# The tracked config keeps CONFIG_INITRAMFS_SOURCE="" so it is machine-neutral.
"$MAWAX_KERNEL_DIR/scripts/config" \
    --file "$MAWAX_KERNEL_OUT/.config" \
    --set-str INITRAMFS_SOURCE "$MAWAX_INITRAMFS_CPIO"

# Phase 10 release hardening option: enable KASLR when MAWAX_RELEASE=1.
# Default dev builds keep KASLR off so make debug GDB breakpoints stay deterministic.
if [[ "${MAWAX_RELEASE:-0}" == "1" ]]; then
    "$MAWAX_KERNEL_DIR/scripts/config" \
        --file "$MAWAX_KERNEL_OUT/.config" \
        --enable RANDOMIZE_BASE
fi

kernel_make olddefconfig

# Catch configuration requests that silently dropped out due to dependencies.
check_config() {
    local symbol="$1"
    local expected="$2"
    local line
    line="$(grep -E "^${symbol}=" "$MAWAX_KERNEL_OUT/.config" || true)"
    if [[ "$expected" == "n" ]]; then
        if grep -qx "# ${symbol} is not set" "$MAWAX_KERNEL_OUT/.config"; then
            return 0
        fi
        # A symbol hidden by unmet dependencies is absent from .config
        # entirely; that is still a disabled configuration.
        if [[ -z "$line" ]] && ! grep -qx "# ${symbol} is not set" "$MAWAX_KERNEL_OUT/.config"; then
            return 0
        fi
    fi
    if [[ "$line" != "${symbol}=${expected}" ]]; then
        die "required kernel option ${symbol}=${expected} was not applied (got: ${line:-unset})"
    fi
}

check_config CONFIG_64BIT y
check_config CONFIG_BLK_DEV_INITRD y
check_config CONFIG_BINFMT_ELF y
check_config CONFIG_EFI y
check_config CONFIG_EFI_STUB y
check_config CONFIG_DEVTMPFS y
check_config CONFIG_VT y
check_config CONFIG_SERIAL_8250_CONSOLE y
check_config CONFIG_FB_EFI y
check_config CONFIG_FB_DEVICE y
check_config CONFIG_FRAMEBUFFER_CONSOLE y
check_config CONFIG_CMDLINE_BOOL y
check_config CONFIG_MODULES n
check_config CONFIG_STACKPROTECTOR_STRONG y
check_config CONFIG_HARDENED_USERCOPY y
check_config CONFIG_FORTIFY_SOURCE y
check_config CONFIG_SECURITY y
check_config CONFIG_SECURITY_DMESG_RESTRICT y
check_config CONFIG_SECURITY_YAMA y
check_config CONFIG_CPU_MITIGATIONS y
check_config CONFIG_STRICT_KERNEL_RWX y
check_config CONFIG_DEVMEM n
check_config CONFIG_VIRTIO_BLK y
check_config CONFIG_EFI_PARTITION y
check_config CONFIG_EXT4_FS y
check_config CONFIG_VFAT_FS y
check_config CONFIG_ISO9660_FS y
check_config CONFIG_BLK_DEV_LOOP y
check_config CONFIG_SATA_AHCI y
check_config CONFIG_BLK_DEV_SR y
check_config CONFIG_BLK_DEV_NVME y
check_config CONFIG_USB_XHCI_HCD y
check_config CONFIG_USB_STORAGE y
check_config CONFIG_HID_SUPPORT y
check_config CONFIG_HID_GENERIC y
check_config CONFIG_USB_HID y
check_config CONFIG_INPUT_EVDEV y
check_config CONFIG_DRM y
check_config CONFIG_DRM_VMWGFX y
check_config CONFIG_FUSION y
check_config CONFIG_FUSION_SPI y
check_config CONFIG_FUSION_SAS y
check_config CONFIG_VMWARE_PVSCSI y
check_config CONFIG_E1000 y
check_config CONFIG_VMXNET3 y
check_config CONFIG_RTC_CLASS y
check_config CONFIG_PSTORE y
check_config CONFIG_EFIVAR_FS y
check_config CONFIG_SECURITYFS y
check_config CONFIG_SECURITY_LOCKDOWN_LSM y
check_config CONFIG_LOCK_DOWN_KERNEL_FORCE_INTEGRITY y
check_config CONFIG_SECCOMP y
check_config CONFIG_SECCOMP_FILTER y
check_config CONFIG_SECURITY_LANDLOCK y
check_config CONFIG_NET y
check_config CONFIG_INET y
check_config CONFIG_IPV6 n
check_config CONFIG_MPTCP n
check_config CONFIG_UNIX n
check_config CONFIG_PACKET n
check_config CONFIG_NETDEVICES y
check_config CONFIG_VIRTIO_NET y
check_config CONFIG_CFG80211 y
check_config CONFIG_MAC80211 y
check_config CONFIG_MAC80211_HWSIM y
check_config CONFIG_BT y

if ! grep -q '^CONFIG_INITRAMFS_SOURCE="' "$MAWAX_KERNEL_OUT/.config"; then
    die "initramfs source was not embedded into the kernel configuration"
fi

jobs="${MAWAX_JOBS:-$(nproc)}"
log "Building Linux $MAWAX_LINUX_VERSION (bzImage, jobs=$jobs, source=$config_origin)"
build_start=$(date +%s)
KBUILD_BUILD_TIMESTAMP="${KBUILD_BUILD_TIMESTAMP:-Thu Dec 25 00:00:00 UTC 2026}" \
KBUILD_BUILD_USER="${KBUILD_BUILD_USER:-mawax}" \
KBUILD_BUILD_HOST="${KBUILD_BUILD_HOST:-mawax}" \
kernel_make -j"$jobs" bzImage
build_seconds=$(( $(date +%s) - build_start ))

bzimage="$MAWAX_KERNEL_OUT/arch/x86/boot/bzImage"
[[ -s "$bzimage" ]] || die "kernel build did not produce $bzimage"

# Never commit an absolute build-machine initramfs path in the tracked config.
if [[ "${MAWAX_WRITE_CONFIG:-0}" == "1" ]]; then
    log "Writing normalized resolved configuration to $MAWAX_KERNEL_CONFIG"
    sed -e 's|^CONFIG_INITRAMFS_SOURCE=.*|CONFIG_INITRAMFS_SOURCE=""|' \
        -- "$MAWAX_KERNEL_OUT/.config" >"$MAWAX_KERNEL_CONFIG"
fi

install -m 0644 -- "$bzimage" "$ARTIFACT_DIR/kernel/bzImage"
install -m 0644 -- "$MAWAX_KERNEL_OUT/System.map" "$ARTIFACT_DIR/kernel/System.map"
# Unstripped kernel ELF for GDB symbol/line debugging (make debug).
install -m 0644 -- "$MAWAX_KERNEL_OUT/vmlinux" "$ARTIFACT_DIR/kernel/vmlinux"
sed -e 's|^CONFIG_INITRAMFS_SOURCE=.*|CONFIG_INITRAMFS_SOURCE=""|' \
    -- "$MAWAX_KERNEL_OUT/.config" >"$ARTIFACT_DIR/kernel/config"

sha256sum -- "$ARTIFACT_DIR/kernel/bzImage" >"$ARTIFACT_DIR/kernel/bzImage.sha256"
log "Kernel build complete in ${build_seconds}s"
log "bzImage: $(du -h "$ARTIFACT_DIR/kernel/bzImage" | awk '{print $1}') ($ARTIFACT_DIR/kernel/bzImage)"
log "sha256:  $(cut -d' ' -f1 "$ARTIFACT_DIR/kernel/bzImage.sha256")"

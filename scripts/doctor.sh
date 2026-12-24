#!/usr/bin/env bash
# Verify that the WSL2 build/test environment has everything Phase 2/3/4 needs.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

missing=0
command -v bash >/dev/null 2>&1 || { echo '  missing: bash'; missing=1; }
for cmd in gcc ld make bison flex bc cpio gzip xz tar sha256sum curl git python3 \
           qemu-system-x86_64 qemu-img gdb xorriso mkfs.fat mmd mcopy dd find sort \
           openssl sbsign sbverify virt-fw-vars mkfs.ext4 mke2fs e2fsck fakeroot; do
    if command -v "$cmd" >/dev/null 2>&1; then
        printf '  ok      %-22s %s\n' "$cmd" "$(command -v "$cmd")"
    else
        printf '  MISSING %-22s\n' "$cmd"
        missing=1
    fi
done

if detected="$(detect_ovmf)"; then
    printf '  ok      %-22s %s\n' "OVMF" "$detected"
else
    printf '  MISSING %-22s (install the ovmf package)\n' "OVMF"
    missing=1
fi

if detected_sb="$(detect_ovmf_secboot)"; then
    printf '  ok      %-22s %s\n' "OVMF Secure Boot" "$detected_sb"
else
    printf '  MISSING %-22s (install the ovmf package)\n' "OVMF Secure Boot"
    missing=1
fi

echo
echo "Environment summary:"
echo "  kernel : $(uname -srmo 2>/dev/null || uname -a)"
echo "  distro : $(. /etc/os-release 2>/dev/null && printf '%s %s' "${ID:-unknown}" "${VERSION_ID:-}")"
echo "  CPUs   : $(nproc 2>/dev/null || echo '?')"
echo "  cache  : $BUILD_DIR"
echo "  output : $ARTIFACT_DIR"
echo "  keys   : $NEXORA_KEY_DIR"
echo "  update : ${NEXORA_UPDATE_KEY_DIR}/update.pub (dev Ed25519 signing key; private key never committed)"

if [[ -e /dev/kvm && -r /dev/kvm && -w /dev/kvm ]]; then
    echo "  KVM    : available (faster QEMU tests)"
else
    echo "  KVM    : not available (QEMU will use TCG software emulation)"
fi

if [[ "$missing" -ne 0 ]]; then
    echo
    die "environment is incomplete; run: bash scripts/setup-wsl.sh"
fi

echo
echo "Phase 4 build environment: OK"

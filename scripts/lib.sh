#!/usr/bin/env bash
# Shared paths and helpers for NEXORA OS build scripts.
# All scripts are safe to run from any current directory.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARTIFACT_DIR="${NEXORA_ARTIFACT_DIR:-$REPO_ROOT/build}"
BUILD_DIR="${NEXORA_BUILD_DIR:-$HOME/.cache/nexora-os/build}"

# shellcheck source=../kernel/source.lock
source "$REPO_ROOT/kernel/source.lock"
# shellcheck source=../third_party/argon2.lock
source "$REPO_ROOT/third_party/argon2.lock"
# shellcheck source=../third_party/tweetnacl.lock
source "$REPO_ROOT/third_party/tweetnacl.lock"

NEXORA_ARGON2_DIR="$BUILD_DIR/third_party/phc-winner-argon2-$NEXORA_ARGON2_VERSION"
NEXORA_ARGON2_OBJ_DIR="$BUILD_DIR/argon2-obj"
NEXORA_TWEETNACL_DIR="$BUILD_DIR/third_party/tweetnacl-$NEXORA_TWEETNACL_VERSION"
NEXORA_TWEETNACL_OBJ_DIR="$BUILD_DIR/tweetnacl-obj"
NEXORA_UPDATE_KEY_DIR="${NEXORA_UPDATE_KEY_DIR:-$BUILD_DIR/update-keys}"

NEXORA_KERNEL_DIR="$BUILD_DIR/src/linux-$NEXORA_LINUX_VERSION"
NEXORA_KERNEL_OUT="$BUILD_DIR/kernel-out"
NEXORA_KERNEL_CONFIG="$REPO_ROOT/kernel/config/nexora-x86_64.config"
NEXORA_KERNEL_FRAGMENT="$REPO_ROOT/kernel/config/nexora-x86_64.fragment"
NEXORA_INITRAMFS_STAGE="$BUILD_DIR/initramfs"
NEXORA_INITRAMFS_CPIO="$BUILD_DIR/initramfs.cpio"
NEXORA_ISO_STAGE="$BUILD_DIR/iso"
NEXORA_ISO="$ARTIFACT_DIR/nexora.iso"
NEXORA_UNSIGNED_ISO="$ARTIFACT_DIR/nexora-unsigned.iso"
NEXORA_ROOTFS_IMAGE="$ARTIFACT_DIR/nexora-rootfs.ext4"
NEXORA_KEY_DIR="${NEXORA_KEY_DIR:-$BUILD_DIR/secureboot-keys}"

# Secure Boot signature database owner GUIDs for this development key set.
# These are only identifiers for PK/KEK/db entries in the OVMF variable store;
# the actual trust anchors are the generated X.509 certificates.
NEXORA_SB_GUID_PK="4e45584f-5241-0001-0001-000000000001"
NEXORA_SB_GUID_KEK="4e45584f-5241-0002-0002-000000000002"
NEXORA_SB_GUID_DB="4e45584f-5241-0003-0003-000000000003"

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

# Compile one NEXORA-owned freestanding binary (raw syscalls, no libc) and
# audit it: no dynamic loader, no undefined symbols, ELF64 x86_64.
compile_freestanding() {
    local src="$1" out="$2"
    shift 2

    gcc \
        -std=gnu11 \
        -Os \
        -Wall \
        -Wextra \
        -Werror \
        -ffreestanding \
        -fno-builtin \
        -fno-stack-protector \
        -fno-asynchronous-unwind-tables \
        -fno-unwind-tables \
        -fno-ident \
        -fno-pic \
        -fno-pie \
        -mno-red-zone \
        -nostdlib \
        -nostartfiles \
        -static \
        -no-pie \
        -Wl,--build-id=none \
        -Wl,-e,_start \
        -I "$REPO_ROOT/system/include" \
        -I "$NEXORA_ARGON2_DIR/include" \
        -I "$NEXORA_ARGON2_DIR/src/blake2" \
        -I "$NEXORA_TWEETNACL_DIR" \
        -o "$out" \
        "$src" "$@"

    if nm -u -- "$out" | grep -q .; then
        nm -u -- "$out" >&2
        die "freestanding binary has undefined symbols: $out"
    fi
    if readelf -l -- "$out" | grep -q 'INTERP'; then
        die "freestanding binary unexpectedly requests a dynamic loader: $out"
    fi
    if ! readelf -h -- "$out" | grep -q 'ELF64'; then
        die "freestanding binary is not an ELF64 executable: $out"
    fi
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

# Locate Secure Boot-capable OVMF firmware. Prints:
#   pflash:<code-path>:<vars-template-path>
# Requires a separate writable vars template to enroll NEXORA keys.
detect_ovmf_secboot() {
    local pair code vars
    local pairs=(
        "/usr/share/OVMF/OVMF_CODE_4M.secboot.fd|/usr/share/OVMF/OVMF_VARS_4M.fd"
        "/usr/share/OVMF/OVMF_CODE_4M.ms.fd|/usr/share/OVMF/OVMF_VARS_4M.fd"
        "/usr/share/ovmf/OVMF_CODE_4M.secboot.fd|/usr/share/ovmf/OVMF_VARS_4M.fd"
        "/usr/share/ovmf/OVMF_CODE_4M.ms.fd|/usr/share/ovmf/OVMF_VARS_4M.fd"
        "/usr/share/OVMF/OVMF_CODE.secboot.fd|/usr/share/OVMF/OVMF_VARS.fd"
        "/usr/share/ovmf/OVMF_CODE.secboot.fd|/usr/share/ovmf/OVMF_VARS.fd"
        "/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd|/usr/share/edk2/x64/OVMF_VARS.4m.fd"
        "/usr/share/edk2/x64/OVMF_CODE.secboot.fd|/usr/share/edk2/x64/OVMF_VARS.fd"
    )
    for pair in "${pairs[@]}"; do
        code="${pair%%|*}"
        vars="${pair#*|}"
        if [[ -f "$code" && -f "$vars" ]]; then
            printf 'pflash:%s:%s\n' "$code" "$vars"
            return 0
        fi
    done
    return 1
}

# Populate global array OVMF_SECBOOT_ARGS using Secure Boot OVMF firmware and
# the supplied enrolled vars store path (created by make_secureboot_vars).
ovmf_secboot_qemu_args() {
    local vars_copy="$1"
    local detected rest code vars_template
    detected="$(detect_ovmf_secboot)" || die "Secure Boot OVMF firmware not found; install the 'ovmf' package"
    rest="${detected#pflash:}"
    code="${rest%%:*}"
    vars_template="${rest#*:}"
    : "$vars_template"
    OVMF_SECBOOT_ARGS=(
        -drive "if=pflash,format=raw,readonly=on,file=$code"
        -drive "if=pflash,format=raw,file=$vars_copy"
    )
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

# ------------------------------------------------------------------
# Secure Boot development key set and variable store (Phase 2)
# ------------------------------------------------------------------

gen_nexora_cert() {
    local name="$1" cn="$2" eku="$3" usage="$4"
    local args=(
        req -x509 -newkey rsa:3072 -nodes -sha256 -days 3650
        -keyout "$NEXORA_KEY_DIR/$name.key"
        -out "$NEXORA_KEY_DIR/$name.crt"
        -subj "/CN=$cn"
        -addext "basicConstraints=critical,CA:TRUE"
        -addext "keyUsage=critical,$usage"
    )
    if [[ -n "$eku" ]]; then
        args+=(-addext "extendedKeyUsage=$eku")
    fi
    openssl "${args[@]}" >/dev/null 2>&1
}

# Generate (once) the NEXORA development PK/KEK/db key set in the WSL build
# cache. Keys never enter the repository or the ISO. This is a development
# trust root; production key custody/enrollment is a later hardening task.
ensure_secureboot_keys() {
    require_command openssl
    local name old_umask

    if [[ -s "$NEXORA_KEY_DIR/pk.key" && -s "$NEXORA_KEY_DIR/pk.crt" &&
          -s "$NEXORA_KEY_DIR/kek.key" && -s "$NEXORA_KEY_DIR/kek.crt" &&
          -s "$NEXORA_KEY_DIR/db.key" && -s "$NEXORA_KEY_DIR/db.crt" ]]; then
        return 0
    fi

    mkdir -p -- "$NEXORA_KEY_DIR"
    log "Generating NEXORA development Secure Boot keys (PK, KEK, db) in $NEXORA_KEY_DIR"
    old_umask="$(umask)"
    umask 077
    rm -f -- "$NEXORA_KEY_DIR/pk.key" "$NEXORA_KEY_DIR/pk.crt" \
             "$NEXORA_KEY_DIR/kek.key" "$NEXORA_KEY_DIR/kek.crt" \
             "$NEXORA_KEY_DIR/db.key" "$NEXORA_KEY_DIR/db.crt"
    gen_nexora_cert pk "NEXORA OS Platform Key" "" "keyCertSign,cRLSign"
    gen_nexora_cert kek "NEXORA OS Key Exchange Key" "" \
        "keyCertSign,cRLSign,digitalSignature"
    gen_nexora_cert db "NEXORA OS Image Signing Key" "codeSigning" \
        "digitalSignature"
    chmod 0600 -- "$NEXORA_KEY_DIR"/*.key
    chmod 0644 -- "$NEXORA_KEY_DIR"/*.crt
    umask "$old_umask"
    log "Secure Boot development keys created (RSA-3072, SHA-256, valid 3650 days)"
}

# Generate (once) the NEXORA development Ed25519 update signing key in the WSL
# build cache. The private key is never committed or shipped; the public key
# (64 hex chars + newline) is staged into the rootfs as
# /etc/nexora/update.pub. Development key only; production key custody is a
# later hardening phase.
ensure_update_keys() {
    require_command openssl
    require_command xxd
    local key="$NEXORA_UPDATE_KEY_DIR/update.key"
    local pub="$NEXORA_UPDATE_KEY_DIR/update.pub.pem"
    local raw="$NEXORA_UPDATE_KEY_DIR/update.pub"
    local old_umask

    if [[ -s "$key" && -s "$pub" && -s "$raw" ]] \
       && grep -Eq '^[0-9a-f]{64}$' "$raw"; then
        return 0
    fi
    mkdir -p -- "$NEXORA_UPDATE_KEY_DIR"
    log "Generating NEXORA development Ed25519 update signing key in $NEXORA_UPDATE_KEY_DIR"
    old_umask="$(umask)"
    umask 077
    rm -f -- "$key" "$pub" "$raw" "$raw.tmp"
    openssl genpkey -algorithm ed25519 -out "$key" >/dev/null 2>&1 \
        || die "failed to generate Ed25519 update key"
    openssl pkey -in "$key" -pubout -out "$pub" >/dev/null 2>&1 \
        || die "failed to derive Ed25519 update public key"
    # SubjectPublicKeyInfo DER for Ed25519 ends with the raw 32-byte key.
    openssl pkey -in "$key" -pubout -outform DER 2>/dev/null \
        | tail -c 32 | xxd -p -c 64 >"$raw.tmp" \
        || die "failed to encode Ed25519 update public key"
    printf '\n' >>"$raw.tmp"
    mv -- "$raw.tmp" "$raw"
    chmod 0600 -- "$key"
    chmod 0644 -- "$pub" "$raw"
    umask "$old_umask"
    log "Update signing development key created (Ed25519, RFC 8032, deterministic signatures)"
}

# Create a writable OVMF variable store with the NEXORA PK/KEK/db enrolled
# and Secure Boot enabled, used to boot signed images under OVMF Secure Boot.
make_secureboot_vars() {
    local output="$1"
    local detected rest code vars_template

    ensure_secureboot_keys
    require_command virt-fw-vars

    detected="$(detect_ovmf_secboot)" || die "Secure Boot OVMF firmware not found; install the 'ovmf' package"
    rest="${detected#pflash:}"
    code="${rest%%:*}"
    vars_template="${rest#*:}"
    : "$code"

    mkdir -p -- "$(dirname -- "$output")"
    rm -f -- "$output"
    virt-fw-vars \
        --input "$vars_template" \
        --output "$output" \
        --set-pk "$NEXORA_SB_GUID_PK" "$NEXORA_KEY_DIR/pk.crt" \
        --add-kek "$NEXORA_SB_GUID_KEK" "$NEXORA_KEY_DIR/kek.crt" \
        --add-db "$NEXORA_SB_GUID_DB" "$NEXORA_KEY_DIR/db.crt" \
        --secure-boot >/dev/null
}

#!/usr/bin/env bash
# Build the persistent NEXORA-owned root filesystem (Phase 2).
#
# The root filesystem contains only NEXORA material: the rootfs/ overlay
# (/etc/nexora-release, /etc/nexora/services.conf) and the compiled
# freestanding NEXORA system manager + services. No host distribution files
# or libraries enter the image. Ownership is normalized to root:root inside a
# fakeroot session and the filesystem is written as a 64 MB ext4 image.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command mke2fs
require_command e2fsck
require_command fakeroot
require_command install
require_command chown
require_command chmod

bash "$REPO_ROOT/scripts/build-system.sh"

system_dir="${NEXORA_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
stage="$BUILD_DIR/rootfs-stage"
image="$ARTIFACT_DIR/nexora-rootfs.ext4"
image_tmp="$image.tmp"
builder="$BUILD_DIR/mkrootfs.sh"
rootfs_size="${NEXORA_ROOTFS_SIZE:-64M}"
rootfs_uuid="6e65786f-7261-4f53-0002-000000000002"
mke2fs_bin="$(command -v mke2fs)"

[[ -s "$system_dir/nexora-init" ]] || die "system binaries missing: $system_dir"
[[ -d "$REPO_ROOT/rootfs" ]] || die "rootfs overlay missing: $REPO_ROOT/rootfs"

log "Staging NEXORA root filesystem overlay + system binaries"
rm -rf -- "$stage"
mkdir -p -- "$stage"
cp -a -- "$REPO_ROOT/rootfs/." "$stage/"

for dir in dev proc sys run tmp \
           etc/nexora sbin usr/libexec var/lib/nexora var/log; do
    mkdir -p -- "$stage/$dir"
done

install -m 0755 -- "$system_dir/nexora-init" "$stage/sbin/nexora-init"
install -m 0755 -- "$system_dir/nexora-boot-report" \
    "$stage/usr/libexec/nexora-boot-report"
install -m 0755 -- "$system_dir/nexora-heartbeat" \
    "$stage/usr/libexec/nexora-heartbeat"
install -m 0755 -- "$system_dir/nexora-restart-probe" \
    "$stage/usr/libexec/nexora-restart-probe"

# Normalize overlay permissions leaked from the Windows filesystem.
find "$stage" -type d -exec chmod 0755 -- {} +
find "$stage" -type f -exec chmod 0644 -- {} +
chmod 0755 -- "$stage/sbin/nexora-init" \
    "$stage/usr/libexec/nexora-boot-report" \
    "$stage/usr/libexec/nexora-heartbeat" \
    "$stage/usr/libexec/nexora-restart-probe"
chmod 1777 -- "$stage/tmp"

# The host user is unprivileged; fakeroot lets chown/chmod report root:root
# ownership and modes to mke2fs when it populates the image from -d.
{
    printf 'set -euo pipefail\n'
    printf 'chown -R 0:0 -- %q\n' "$stage"
    printf 'chmod 0755 -- %q %q %q\n' \
        "$stage" "$stage/run" "$stage/var/lib/nexora"
    printf 'chmod 1777 -- %q\n' "$stage/tmp"
    printf 'E2FSPROGS_FAKE_TIME=1767225600 %q -q -F -t ext4 -b 4096 -I 256 \\\n' "$mke2fs_bin"
    printf '  -L NEXORA_ROOT -U %q \\\n' "$rootfs_uuid"
    printf '  -E root_owner=0:0,lazy_itable_init=0,lazy_journal_init=0,nodiscard \\\n'
    printf '  -d %q %q %q\n' "$stage" "$image_tmp" "$rootfs_size"
} >"$builder"

mkdir -p -- "$ARTIFACT_DIR"
rm -f -- "$image_tmp"
log "Creating $rootfs_size ext4 NEXORA root filesystem image"
fakeroot -- bash "$builder"

[[ -s "$image_tmp" ]] || die "rootfs image was not created"
e2fsck -fn -- "$image_tmp" >"$BUILD_DIR/rootfs-e2fsck.log" 2>&1 || {
    cat "$BUILD_DIR/rootfs-e2fsck.log" >&2
    die "rootfs image failed e2fsck"
}

rm -f -- "$image"
mv -- "$image_tmp" "$image"
sha256sum -- "$image" >"$image.sha256"

log "Root filesystem ready: $(du -h "$image" | awk '{print $1}') ($image)"
log "Root filesystem sha256: $(cut -d' ' -f1 "$image.sha256")"
log "e2fsck clean; contents: /sbin/nexora-init, /usr/libexec/nexora-{boot-report,heartbeat,restart-probe}, /etc/nexora/services.conf"

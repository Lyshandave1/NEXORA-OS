#!/usr/bin/env bash
# Build the persistent NEXORA-owned root filesystem (Phase 3/4 / M4).
#
# The root filesystem contains only NEXORA material: the rootfs/ overlay,
# compiled freestanding NEXORA system manager, services and Phase 3/4 userland
# (login, shell, sandbox, probe, package manager, app runtime, update tool,
# passwd helper), the deterministic signed NEXORA .nxp packages, the signed
# update bundle with its negative fixtures, the development Ed25519 update
# public key, and the development Argon2id account file generated with the
# NEXORA passwd helper. No host distribution files or libraries enter the
# image. Ownership is normalized to root:root (except the unprivileged user
# home) inside a fakeroot session and written as a 64 MB ext4 image.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command mke2fs
require_command e2fsck
require_command fakeroot
require_command install
require_command chown
require_command chmod

bash "$REPO_ROOT/scripts/build-system.sh"
bash "$REPO_ROOT/scripts/build-updates.sh"
bash "$REPO_ROOT/scripts/build-ui.sh"
ensure_update_keys

system_dir="${NEXORA_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
packages_dir="${NEXORA_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
apps_dir="${NEXORA_APPS_DIR:-$ARTIFACT_DIR/apps}"
updates_dir="${NEXORA_UPDATES_DIR:-$ARTIFACT_DIR/updates}"
stage="$BUILD_DIR/rootfs-stage"
image="$ARTIFACT_DIR/nexora-rootfs.ext4"
image_tmp="$image.tmp"
builder="$BUILD_DIR/mkrootfs.sh"
rootfs_size="${NEXORA_ROOTFS_SIZE:-64M}"
rootfs_uuid="6e65786f-7261-4f53-0002-000000000002"
mke2fs_bin="$(command -v mke2fs)"

[[ -s "$system_dir/nexora-init" ]] || die "system binaries missing: $system_dir"
[[ -s "$system_dir/nexora-login" ]] || die "Phase 3 login binary missing: $system_dir"
[[ -d "$REPO_ROOT/rootfs" ]] || die "rootfs overlay missing: $REPO_ROOT/rootfs"

log "Staging NEXORA root filesystem overlay + system/userland binaries"
rm -rf -- "$stage"
mkdir -p -- "$stage"
cp -a -- "$REPO_ROOT/rootfs/." "$stage/"

for dir in dev proc sys run tmp root home home/nexora media media/iso media/usb mnt \
           etc/nexora etc/nexora/apps opt/nexora-runtime sbin usr/bin usr/libexec \
           usr/share/nexora/ui \
           var/lib/nexora var/lib/nexora/packages \
           var/lib/nexora/updates var/lib/nexora/ui var/log; do
    mkdir -p -- "$stage/$dir"
done

install -m 0755 -- "$system_dir/nexora-init" "$stage/sbin/nexora-init"
install -m 0755 -- "$system_dir/nexora-login" "$stage/sbin/nexora-login"
for tool in nexora-sh nexora-sandbox nexora-probe nexora-pkg nexora-app \
            nexora-update nexora-passwd nexora-install nexora-net \
            nexora-audio nexora-vault; do
    install -m 0755 -- "$system_dir/$tool" "$stage/usr/bin/$tool"
done
install -m 0755 -- "$system_dir/nexora-boot-report" \
    "$stage/usr/libexec/nexora-boot-report"
install -m 0755 -- "$system_dir/nexora-heartbeat" \
    "$stage/usr/libexec/nexora-heartbeat"
install -m 0755 -- "$system_dir/nexora-restart-probe" \
    "$stage/usr/libexec/nexora-restart-probe"
install -m 0755 -- "$system_dir/nexora-splash" \
    "$stage/usr/libexec/nexora-splash"
install -m 0755 -- "$system_dir/nexora-desktop" \
    "$stage/usr/bin/nexora-desktop"

# Phase 5 session selection: the default image boots to the graphical login
# and desktop. A second "shell" variant (nexora-rootfs-shell.ext4) keeps the
# text login/shell session used by the M3/M4 regression tests and debug runs.
printf 'desktop\n' >"$stage/etc/nexora/session.conf"

shopt -s nullglob
packages=("$packages_dir"/*.nxp "$apps_dir"/*.nxp)
updates=("$updates_dir"/*)
shopt -u nullglob
(( ${#packages[@]} > 0 )) || die "no .nxp packages built in $packages_dir or $apps_dir"
(( ${#updates[@]} > 0 )) || die "no update artifacts built in $updates_dir"
for package in "${packages[@]}"; do
    install -m 0644 -- "$package" "$stage/var/lib/nexora/packages/"
done
for artifact in "${updates[@]}"; do
    install -m 0644 -- "$artifact" "$stage/var/lib/nexora/updates/"
done
install -m 0644 -- "$NEXORA_UPDATE_KEY_DIR/update.pub" \
    "$stage/etc/nexora/update.pub"
install -m 0644 -- "$ARTIFACT_DIR/ui/nexora-desktop.nxui" \
    "$stage/usr/share/nexora/ui/nexora-desktop.nxui"
install -m 0644 -- "$ARTIFACT_DIR/ui/nexora-desktop-tampered.nxui" \
    "$stage/var/lib/nexora/ui/nexora-desktop-tampered.nxui"

# Generate development Argon2id account records at image build time with the
# NEXORA freestanding passwd helper. Salts/passwords are development-only and
# documented in docs/security.md; the deferred installer will enroll unique
# credentials per machine.
log "Generating /etc/nexora/users.conf (Argon2id, dev accounts)"
root_hash="$("$system_dir/nexora-passwd" hash \
    --salt 4e45584f524100000000000000000001 --m 16384 --t 2 --p 1 nexora-dev)"
user_hash="$("$system_dir/nexora-passwd" hash \
    --salt 4e45584f524100000000000000000002 --m 16384 --t 2 --p 1 nexora-user)"
case "$root_hash" in
    '$argon2id$v=19$m=16384,t=2,p=1$'*) ;;
    *) die "nexora-passwd produced an unexpected root hash: $root_hash" ;;
esac
case "$user_hash" in
    '$argon2id$v=19$m=16384,t=2,p=1$'*) ;;
    *) die "nexora-passwd produced an unexpected user hash: $user_hash" ;;
esac
{
    printf '%s\n' "# NEXORA OS development account database (Phase 3 M3 dev image)"
    printf '%s\n' "# Format: <name>:<uid>:<gid>:<home>:<PHC Argon2id string>"
    printf 'root:0:0:/root:%s\n' "$root_hash"
    printf 'nexora:1000:1000:/home/nexora:%s\n' "$user_hash"
} >"$stage/etc/nexora/users.conf"

# Normalize overlay permissions leaked from the Windows filesystem.
find "$stage" -type d -exec chmod 0755 -- {} +
find "$stage" -type f -exec chmod 0644 -- {} +
chmod 0755 -- "$stage/sbin/nexora-init" \
    "$stage/sbin/nexora-login" \
    "$stage/usr/bin/nexora-sh" \
    "$stage/usr/bin/nexora-sandbox" \
    "$stage/usr/bin/nexora-probe" \
    "$stage/usr/bin/nexora-pkg" \
    "$stage/usr/bin/nexora-app" \
    "$stage/usr/bin/nexora-update" \
    "$stage/usr/bin/nexora-passwd" \
    "$stage/usr/bin/nexora-install" \
    "$stage/usr/bin/nexora-net" \
    "$stage/usr/bin/nexora-audio" \
    "$stage/usr/bin/nexora-vault" \
    "$stage/usr/bin/nexora-desktop" \
    "$stage/usr/libexec/nexora-boot-report" \
    "$stage/usr/libexec/nexora-heartbeat" \
    "$stage/usr/libexec/nexora-restart-probe" \
    "$stage/usr/libexec/nexora-splash"
chmod 0600 -- "$stage/etc/nexora/users.conf"
chmod 0700 -- "$stage/root"
chmod 1777 -- "$stage/tmp"

# The host user is unprivileged; fakeroot lets chown/chmod report ownership
# and modes to mke2fs when it populates the image from -d. Only the
# unprivileged account home is owned by uid/gid 1000; everything else is root.
{
    printf 'set -euo pipefail\n'
    printf 'chown -R 0:0 -- %q\n' "$stage"
    printf 'chown 1000:1000 -- %q\n' "$stage/home/nexora"
    printf 'chmod 0755 -- %q %q %q %q %q\n' \
        "$stage" "$stage/run" "$stage/var/lib/nexora" "$stage/home" \
        "$stage/home/nexora"
    printf 'chmod 0700 -- %q\n' "$stage/root"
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
log "e2fsck clean; contains NEXORA PID 1 + services + login/splash/desktop/shell/sandbox/app runtime/pkg/update + signed packages/update bundle + update.pub + users.conf"

# Phase 5 shell-session variant: identical image except session.conf selects
# the text login + shell session. Used by the M3/M4 regression tests and the
# GDB debug test so the default desktop image can stay graphical.
shell_stage="$BUILD_DIR/rootfs-stage-shell"
shell_image="$ARTIFACT_DIR/nexora-rootfs-shell.ext4"
shell_image_tmp="$shell_image.tmp"
shell_builder="$BUILD_DIR/mkrootfs-shell.sh"
rm -rf -- "$shell_stage"
cp -a -- "$stage" "$shell_stage"
printf 'shell\n' >"$shell_stage/etc/nexora/session.conf"
{
    printf 'set -euo pipefail\n'
    printf 'chown -R 0:0 -- %q\n' "$shell_stage"
    printf 'chown 1000:1000 -- %q\n' "$shell_stage/home/nexora"
    printf 'chmod 0755 -- %q %q %q %q %q\n' \
        "$shell_stage" "$shell_stage/run" "$shell_stage/var/lib/nexora" \
        "$shell_stage/home" "$shell_stage/home/nexora"
    printf 'chmod 0700 -- %q\n' "$shell_stage/root"
    printf 'chmod 1777 -- %q\n' "$shell_stage/tmp"
    printf 'E2FSPROGS_FAKE_TIME=1767225600 %q -q -F -t ext4 -b 4096 -I 256 \\\n' "$mke2fs_bin"
    printf '  -L NEXORA_ROOT -U %q \\\n' "6e65786f-7261-4f53-0002-000000000003"
    printf '  -E root_owner=0:0,lazy_itable_init=0,lazy_journal_init=0,nodiscard \\\n'
    printf '  -d %q %q %q\n' "$shell_stage" "$shell_image_tmp" "$rootfs_size"
} >"$shell_builder"

rm -f -- "$shell_image_tmp"
log "Creating $rootfs_size ext4 NEXORA shell-session root filesystem variant"
fakeroot -- bash "$shell_builder"
[[ -s "$shell_image_tmp" ]] || die "shell rootfs image was not created"
e2fsck -fn -- "$shell_image_tmp" >"$BUILD_DIR/rootfs-shell-e2fsck.log" 2>&1 || {
    cat "$BUILD_DIR/rootfs-shell-e2fsck.log" >&2
    die "shell rootfs image failed e2fsck"
}
rm -f -- "$shell_image"
mv -- "$shell_image_tmp" "$shell_image"
sha256sum -- "$shell_image" >"$shell_image.sha256"
log "Shell-session root filesystem ready: $(du -h "$shell_image" | awk '{print $1}') ($shell_image)"

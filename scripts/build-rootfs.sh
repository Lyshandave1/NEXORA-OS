#!/usr/bin/env bash
# Build the persistent MAWAX-owned root filesystem (Phase 3/4 / M4).
#
# The root filesystem contains only MAWAX material: the rootfs/ overlay,
# compiled freestanding MAWAX system manager, services and Phase 3/4 userland
# (login, shell, sandbox, probe, package manager, app runtime, update tool,
# passwd helper), the deterministic signed MAWAX .nxp packages, the signed
# update bundle with its negative fixtures, the development Ed25519 update
# public key, and the development Argon2id account file generated with the
# MAWAX passwd helper. No host distribution files or libraries enter the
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
bash "$REPO_ROOT/scripts/build-musl.sh"
bash "$REPO_ROOT/scripts/build-tls.sh"
ensure_update_keys

system_dir="${MAWAX_SYSTEM_DIR:-$ARTIFACT_DIR/system}"
packages_dir="${MAWAX_PACKAGES_DIR:-$ARTIFACT_DIR/packages}"
apps_dir="${MAWAX_APPS_DIR:-$ARTIFACT_DIR/apps}"
updates_dir="${MAWAX_UPDATES_DIR:-$ARTIFACT_DIR/updates}"
stage="$BUILD_DIR/rootfs-stage"
image="$ARTIFACT_DIR/mawax-rootfs.ext4"
image_tmp="$image.tmp"
builder="$BUILD_DIR/mkrootfs.sh"
rootfs_size="${MAWAX_ROOTFS_SIZE:-64M}"
rootfs_uuid="6e65786f-7261-4f53-0002-000000000002"
mke2fs_bin="$(command -v mke2fs)"

[[ -s "$system_dir/mawax-init" ]] || die "system binaries missing: $system_dir"
[[ -s "$system_dir/mawax-login" ]] || die "Phase 3 login binary missing: $system_dir"
[[ -d "$REPO_ROOT/rootfs" ]] || die "rootfs overlay missing: $REPO_ROOT/rootfs"

log "Staging MAWAX root filesystem overlay + system/userland binaries"
rm -rf -- "$stage"
mkdir -p -- "$stage"
cp -a -- "$REPO_ROOT/rootfs/." "$stage/"

for dir in dev proc sys run tmp root home home/mawax media media/iso media/usb mnt \
           etc/mawax etc/mawax/apps opt/mawax-runtime sbin usr/bin usr/libexec \
           usr/share/mawax/ui \
           var/lib/mawax var/lib/mawax/packages \
           var/lib/mawax/updates var/lib/mawax/ui var/log; do
    mkdir -p -- "$stage/$dir"
done

install -m 0755 -- "$system_dir/mawax-init" "$stage/sbin/mawax-init"
install -m 0755 -- "$system_dir/mawax-login" "$stage/sbin/mawax-login"
for tool in mawax-sh mawax-sandbox mawax-probe mawax-pkg mawax-app \
            mawax-update mawax-passwd mawax-install mawax-net \
            mawax-audio mawax-vault; do
    install -m 0755 -- "$system_dir/$tool" "$stage/usr/bin/$tool"
done
install -m 0755 -- "$system_dir/mawax-boot-report" \
    "$stage/usr/libexec/mawax-boot-report"
install -m 0755 -- "$system_dir/mawax-heartbeat" \
    "$stage/usr/libexec/mawax-heartbeat"
install -m 0755 -- "$system_dir/mawax-restart-probe" \
    "$stage/usr/libexec/mawax-restart-probe"
install -m 0755 -- "$system_dir/mawax-splash" \
    "$stage/usr/libexec/mawax-splash"
install -m 0755 -- "$system_dir/mawax-netd" \
    "$stage/usr/libexec/mawax-netd"
install -m 0755 -- "$system_dir/mawax-desktop" \
    "$stage/usr/bin/mawax-desktop"

# Phase 9 isolated musl 1.2.5 POSIX runtime (/opt/mawax-runtime)
mkdir -p -- "$stage/opt/mawax-runtime/lib" "$stage/opt/mawax-runtime/bin"
install -m 0755 -- "$ARTIFACT_DIR/runtime/lib/libc.so" \
    "$stage/opt/mawax-runtime/lib/libc.so"
ln -sfn libc.so "$stage/opt/mawax-runtime/lib/ld-musl-x86_64.so.1"
install -m 0755 -- "$ARTIFACT_DIR/runtime/bin/mawazos-posix-demo" \
    "$stage/opt/mawax-runtime/bin/mawazos-posix-demo"
install -m 0755 -- "$ARTIFACT_DIR/runtime/bin/mawazos-https" \
    "$stage/opt/mawax-runtime/bin/mawazos-https"

# Phase 5 session selection: the default image boots to the graphical login
# and desktop. A second "shell" variant (mawax-rootfs-shell.ext4) keeps the
# text login/shell session used by the M3/M4 regression tests and debug runs.
printf 'desktop\n' >"$stage/etc/mawax/session.conf"

shopt -s nullglob
packages=("$packages_dir"/*.nxp "$apps_dir"/*.nxp)
updates=("$updates_dir"/*)
shopt -u nullglob
(( ${#packages[@]} > 0 )) || die "no .nxp packages built in $packages_dir or $apps_dir"
(( ${#updates[@]} > 0 )) || die "no update artifacts built in $updates_dir"
for package in "${packages[@]}"; do
    install -m 0644 -- "$package" "$stage/var/lib/mawax/packages/"
done
for artifact in "${updates[@]}"; do
    install -m 0644 -- "$artifact" "$stage/var/lib/mawax/updates/"
done
install -m 0644 -- "$MAWAX_UPDATE_KEY_DIR/update.pub" \
    "$stage/etc/mawax/update.pub"
install -m 0644 -- "$ARTIFACT_DIR/ui/mawax-desktop.nxui" \
    "$stage/usr/share/mawax/ui/mawax-desktop.nxui"
install -m 0644 -- "$ARTIFACT_DIR/ui/mawax-desktop-tampered.nxui" \
    "$stage/var/lib/mawax/ui/mawax-desktop-tampered.nxui"

# Generate development Argon2id account records at image build time with the
# MAWAX freestanding passwd helper. Salts/passwords are development-only and
# documented in docs/security.md; the deferred installer will enroll unique
# credentials per machine.
log "Generating /etc/mawax/users.conf (Argon2id, dev accounts)"
root_hash="$("$system_dir/mawax-passwd" hash \
    --salt 4e45584f524100000000000000000001 --m 16384 --t 2 --p 1 mawax-dev)"
user_hash="$("$system_dir/mawax-passwd" hash \
    --salt 4e45584f524100000000000000000002 --m 16384 --t 2 --p 1 mawax-user)"
case "$root_hash" in
    '$argon2id$v=19$m=16384,t=2,p=1$'*) ;;
    *) die "mawax-passwd produced an unexpected root hash: $root_hash" ;;
esac
case "$user_hash" in
    '$argon2id$v=19$m=16384,t=2,p=1$'*) ;;
    *) die "mawax-passwd produced an unexpected user hash: $user_hash" ;;
esac
{
    printf '%s\n' "# MAWAX OS development account database (Phase 3 M3 dev image)"
    printf '%s\n' "# Format: <name>:<uid>:<gid>:<home>:<PHC Argon2id string>"
    printf 'root:0:0:/root:%s\n' "$root_hash"
    printf 'mawax:1000:1000:/home/mawax:%s\n' "$user_hash"
} >"$stage/etc/mawax/users.conf"

# Normalize overlay permissions leaked from the Windows filesystem.
find "$stage" -type d -exec chmod 0755 -- {} +
find "$stage" -type f -exec chmod 0644 -- {} +
chmod 0755 -- "$stage/sbin/mawax-init" \
    "$stage/sbin/mawax-login" \
    "$stage/usr/bin/mawax-sh" \
    "$stage/usr/bin/mawax-sandbox" \
    "$stage/usr/bin/mawax-probe" \
    "$stage/usr/bin/mawax-pkg" \
    "$stage/usr/bin/mawax-app" \
    "$stage/usr/bin/mawax-update" \
    "$stage/usr/bin/mawax-passwd" \
    "$stage/usr/bin/mawax-install" \
    "$stage/usr/bin/mawax-net" \
    "$stage/usr/bin/mawax-audio" \
    "$stage/usr/bin/mawax-vault" \
    "$stage/usr/bin/mawax-desktop" \
    "$stage/usr/libexec/mawax-boot-report" \
    "$stage/usr/libexec/mawax-heartbeat" \
    "$stage/usr/libexec/mawax-restart-probe" \
    "$stage/usr/libexec/mawax-splash" \
    "$stage/usr/libexec/mawax-netd" \
    "$stage/opt/mawax-runtime/lib/libc.so" \
    "$stage/opt/mawax-runtime/bin/mawazos-posix-demo" \
    "$stage/opt/mawax-runtime/bin/mawazos-https"
chmod 0600 -- "$stage/etc/mawax/users.conf"
chmod 0700 -- "$stage/root"
chmod 1777 -- "$stage/tmp"

# The host user is unprivileged; fakeroot lets chown/chmod report ownership
# and modes to mke2fs when it populates the image from -d. Only the
# unprivileged account home is owned by uid/gid 1000; everything else is root.
{
    printf 'set -euo pipefail\n'
    printf 'chown -R 0:0 -- %q\n' "$stage"
    printf 'chown 1000:1000 -- %q\n' "$stage/home/mawax"
    printf 'chmod 0755 -- %q %q %q %q %q\n' \
        "$stage" "$stage/run" "$stage/var/lib/mawax" "$stage/home" \
        "$stage/home/mawax"
    printf 'chmod 0700 -- %q\n' "$stage/root"
    printf 'chmod 1777 -- %q\n' "$stage/tmp"
    printf 'E2FSPROGS_FAKE_TIME=1767225600 %q -q -F -t ext4 -b 4096 -I 256 \\\n' "$mke2fs_bin"
    printf '  -L MAWAX_ROOT -U %q \\\n' "$rootfs_uuid"
    printf '  -E root_owner=0:0,lazy_itable_init=0,lazy_journal_init=0,nodiscard \\\n'
    printf '  -d %q %q %q\n' "$stage" "$image_tmp" "$rootfs_size"
} >"$builder"

mkdir -p -- "$ARTIFACT_DIR"
rm -f -- "$image_tmp"
log "Creating $rootfs_size ext4 MAWAX root filesystem image"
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
log "e2fsck clean; contains MAWAX PID 1 + services + login/splash/desktop/shell/sandbox/app runtime/pkg/update + signed packages/update bundle + update.pub + users.conf"

# Phase 5 shell-session variant: identical image except session.conf selects
# the text login + shell session. Used by the M3/M4 regression tests and the
# GDB debug test so the default desktop image can stay graphical.
shell_stage="$BUILD_DIR/rootfs-stage-shell"
shell_image="$ARTIFACT_DIR/mawax-rootfs-shell.ext4"
shell_image_tmp="$shell_image.tmp"
shell_builder="$BUILD_DIR/mkrootfs-shell.sh"
rm -rf -- "$shell_stage"
cp -a -- "$stage" "$shell_stage"
printf 'shell\n' >"$shell_stage/etc/mawax/session.conf"
{
    printf 'set -euo pipefail\n'
    printf 'chown -R 0:0 -- %q\n' "$shell_stage"
    printf 'chown 1000:1000 -- %q\n' "$shell_stage/home/mawax"
    printf 'chmod 0755 -- %q %q %q %q %q\n' \
        "$shell_stage" "$shell_stage/run" "$shell_stage/var/lib/mawax" \
        "$shell_stage/home" "$shell_stage/home/mawax"
    printf 'chmod 0700 -- %q\n' "$shell_stage/root"
    printf 'chmod 1777 -- %q\n' "$shell_stage/tmp"
    printf 'E2FSPROGS_FAKE_TIME=1767225600 %q -q -F -t ext4 -b 4096 -I 256 \\\n' "$mke2fs_bin"
    printf '  -L MAWAX_ROOT -U %q \\\n' "6e65786f-7261-4f53-0002-000000000003"
    printf '  -E root_owner=0:0,lazy_itable_init=0,lazy_journal_init=0,nodiscard \\\n'
    printf '  -d %q %q %q\n' "$shell_stage" "$shell_image_tmp" "$rootfs_size"
} >"$shell_builder"

rm -f -- "$shell_image_tmp"
log "Creating $rootfs_size ext4 MAWAX shell-session root filesystem variant"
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

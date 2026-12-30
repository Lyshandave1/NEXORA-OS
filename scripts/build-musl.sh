#!/usr/bin/env bash
# Download, verify, and build pinned upstream musl 1.2.5 into an isolated
# /opt/mawax-runtime/ sysroot and compile the POSIX verification binary.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
source "$REPO_ROOT/third_party/musl.lock"

require_command curl
require_command tar
require_command make
require_command gcc
require_command sha256sum

dl_dir="$BUILD_DIR/downloads"
src_dir="$BUILD_DIR/third_party/musl-$MUSL_VERSION"
musl_build="$BUILD_DIR/musl-build"
musl_prefix="$BUILD_DIR/musl-sysroot"
out_runtime="$ARTIFACT_DIR/runtime"

mkdir -p -- "$dl_dir" "$BUILD_DIR/third_party" "$out_runtime/lib" "$out_runtime/bin"

tarball="$dl_dir/musl-$MUSL_VERSION.tar.gz"
if [[ ! -s "$tarball" ]]; then
    log "Downloading musl $MUSL_VERSION from $MUSL_URL"
    curl -fsSL --retry 3 -o "$tarball.tmp" "$MUSL_URL"
    mv -- "$tarball.tmp" "$tarball"
fi

actual_sha="$(sha256sum -- "$tarball" | awk '{print $1}')"
if [[ "$actual_sha" != "$MUSL_SHA256" ]]; then
    die "musl tarball SHA-256 mismatch: expected $MUSL_SHA256, got $actual_sha"
fi

if [[ ! -x "$musl_prefix/bin/musl-gcc" || ! -s "$musl_prefix/lib/libc.so" ]]; then
    log "Extracting and building pinned musl $MUSL_VERSION (isolated /opt/mawax-runtime)"
    rm -rf -- "$src_dir" "$musl_build" "$musl_prefix"
    tar -xzf "$tarball" -C "$BUILD_DIR/third_party"
    mkdir -p -- "$musl_build"
    (
        cd "$musl_build"
        "$src_dir/configure" \
            --prefix="$musl_prefix" \
            --syslibdir="/opt/mawax-runtime/lib" \
            --enable-shared \
            --enable-static \
            >/dev/null
        make -j"$(nproc)" >/dev/null
        make install DESTDIR="" >/dev/null || true
        # Install libraries/headers/wrapper without touching host /opt
        make install-libs install-headers install-tools \
            syslibdir="$musl_prefix/lib" >/dev/null
    )
    [[ -s "$musl_prefix/lib/libc.so" ]] || die "musl libc.so was not built"
fi

cp -f -- "$musl_prefix/lib/libc.so" "$out_runtime/lib/libc.so"
ln -sfn libc.so "$out_runtime/lib/ld-musl-x86_64.so.1"

log "Compiling isolated POSIX/musl demo app (dynamic against /opt/mawax-runtime/lib)"
"$musl_prefix/bin/musl-gcc" -Os -Wall -Wextra \
    -Wl,-dynamic-linker,/opt/mawax-runtime/lib/ld-musl-x86_64.so.1 \
    -Wl,-rpath,/opt/mawax-runtime/lib \
    -o "$out_runtime/bin/mawazos-posix-demo" \
    "$REPO_ROOT/applications/posix-demo/mawazos_posix_demo.c"

log "Isolated musl $MUSL_VERSION runtime ready: $out_runtime ($(du -sh "$out_runtime" | awk '{print $1}'))"

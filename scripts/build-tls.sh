#!/usr/bin/env bash
# Download and build pinned upstream mbedTLS 3.6.2 (Apache-2.0) against our
# isolated musl 1.2.5 sysroot, then compile /opt/mawax-runtime/bin/mawazos-https.

source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

require_command curl
require_command tar
require_command make

bash "$REPO_ROOT/scripts/build-musl.sh"

MBEDTLS_VERSION="3.6.2"
MBEDTLS_URL="https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.2/mbedtls-3.6.2.tar.bz2"

dl_dir="$BUILD_DIR/downloads"
src_dir="$BUILD_DIR/third_party/mbedtls-$MBEDTLS_VERSION"
musl_prefix="$BUILD_DIR/musl-sysroot"
out_runtime="$ARTIFACT_DIR/runtime"

mkdir -p -- "$dl_dir" "$BUILD_DIR/third_party" "$out_runtime/bin"

tarball="$dl_dir/mbedtls-$MBEDTLS_VERSION.tar.bz2"
if [[ ! -s "$tarball" ]]; then
    log "Downloading mbedTLS $MBEDTLS_VERSION (Apache-2.0)"
    curl -fsSL --retry 3 -o "$tarball.tmp" "$MBEDTLS_URL"
    mv -- "$tarball.tmp" "$tarball"
fi

if [[ ! -s "$src_dir/library/libmbedtls.a" ]]; then
    log "Extracting and compiling pinned mbedTLS $MBEDTLS_VERSION with musl-gcc"
    rm -rf -- "$src_dir"
    tar -xjf "$tarball" -C "$BUILD_DIR/third_party"
    (
        cd "$src_dir/library"
        make -j"$(nproc)" \
            CC="$musl_prefix/bin/musl-gcc" \
            CFLAGS="-Os -I../include" \
            libmbedcrypto.a libmbedx509.a libmbedtls.a >/dev/null
    )
fi

log "Compiling isolated TLS 1.2/1.3 HTTPS client (mawazos-https)"
"$musl_prefix/bin/musl-gcc" -Os -Wall -Wextra \
    -I"$src_dir/include" \
    -Wl,-dynamic-linker,/opt/mawax-runtime/lib/ld-musl-x86_64.so.1 \
    -Wl,-rpath,/opt/mawax-runtime/lib \
    -o "$out_runtime/bin/mawazos-https" \
    "$REPO_ROOT/applications/https-client/mawazos_https.c" \
    "$src_dir/library/libmbedtls.a" \
    "$src_dir/library/libmbedx509.a" \
    "$src_dir/library/libmbedcrypto.a"

log "Isolated HTTPS/TLS client ready: $out_runtime/bin/mawazos-https ($(du -h "$out_runtime/bin/mawazos-https" | awk '{print $1}'))"

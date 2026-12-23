#!/usr/bin/env bash
# Provision the NEXORA OS build environment inside Ubuntu on WSL2.
# This installs host build/test tools only. None of these packages are placed
# in the NEXORA OS image except the pinned upstream Linux kernel source, which
# is compiled into the image.

set -euo pipefail

if [[ "${EUID}" -eq 0 ]]; then
    SUDO=()
else
    SUDO=(sudo)
fi

export DEBIAN_FRONTEND=noninteractive

"${SUDO[@]}" apt-get update
"${SUDO[@]}" apt-get install -y --no-install-recommends \
    bc \
    bison \
    build-essential \
    ca-certificates \
    cpio \
    curl \
    dosfstools \
    e2fsprogs \
    fakeroot \
    flex \
    gdb \
    git \
    gzip \
    libelf-dev \
    libncurses-dev \
    libssl-dev \
    mtools \
    openssl \
    ovmf \
    python3 \
    python3-virt-firmware \
    qemu-system-gui \
    qemu-system-x86 \
    qemu-utils \
    sbsigntool \
    tar \
    xz-utils \
    xorriso

printf '[nexora] WSL2 build environment installed. Run: make doctor\n'

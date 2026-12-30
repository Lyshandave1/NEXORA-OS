# MAWAX OS - Phase 5 build entry points
# Run from an Ubuntu WSL2 terminal in the repository root.

SHELL := /bin/bash
.DEFAULT_GOAL := help

.PHONY: help doctor fetch keys init system packages apps updates rootfs kernel iso run test test-package test-update test-userland test-m4 test-m5 test-m6a test-m6b-m10 test-lowend test-interaction test-net test-audio-runtime debug clean

help:
	@printf '%s\n' \
		'MAWAX OS - Phase 5 (M5) targets' \
		'' \
		'  make doctor        Check the WSL2 build/test environment' \
		'  make fetch         Download + verify the pinned Linux kernel source' \
		'  make keys          Generate the MAWAX development Secure Boot keys' \
		'  make init          Build stage 1 mawax-init and the tiny initramfs' \
		'  make system        Build the MAWAX system manager + service + userland + desktop binaries' \
		'  make packages      Build the signed deterministic .nxp demo package' \
		'  make apps          Build the SDK sample app welcome as a signed .nxp package' \
		'  make updates       Build signed packages, the SDK app and the signed update bundle' \
		'  make rootfs        Build the persistent ext4 MAWAX root filesystems (desktop + shell variant)' \
		'  make kernel        Build the MAWAX Linux kernel (embeds stage 1 initramfs)' \
		'  make iso           Build signed UEFI ISO + unsigned companion ISO' \
		'  make run           Boot signed ISO in QEMU/OVMF Secure Boot' \
		'  make test          Run package, update, boot, userland, M4 and M5 desktop tests' \
		'  make test-package  Host reproducibility/signature test for signed NXPKG2 .nxp' \
		'  make test-update   Host reproducibility/signature test for NXUPD1 update bundles' \
		'  make test-userland Secure Boot QEMU Phase 3 login/shell/sandbox/pkg test' \
		'  make test-m4       Secure Boot QEMU Phase 4 signed update/rollback/app test' \
		'  make test-m5       Secure Boot QEMU Phase 5 graphical desktop/software render test' \
		'  make test-m6a      Secure Boot QEMU Phase 6A installer + installed-disk sign-in test' \
		'  make test-m6b-m10  Secure Boot QEMU Phases 6B/7/8/10 hardware, net, Settings UI & anti-rollback test' \
		'  make test-lowend   Secure Boot QEMU 512 MB / 1 vCPU / no-GPU low-end test' \
		'  make test-interaction Secure Boot QEMU real evdev/QMP mouse-keyboard interaction test' \
		'  make test-net      Secure Boot QEMU live DHCPv4/Ethernet/DNS + seccomp test' \
		'  make debug         Secure Boot QEMU + GDB breakpoint verification' \
		'  make clean         Remove generated artifacts (keeps source cache)' \
		'' \
		'First time in WSL2: bash scripts/setup-wsl.sh'

doctor:
	@bash scripts/doctor.sh

fetch:
	@bash scripts/fetch-kernel.sh

keys:
	@bash scripts/build-keys.sh

init:
	@bash scripts/build-init.sh

system:
	@bash scripts/build-system.sh

packages:
	@bash scripts/build-packages.sh

apps:
	@bash scripts/build-apps.sh

updates:
	@bash scripts/build-updates.sh

rootfs:
	@bash scripts/build-rootfs.sh

kernel:
	@bash scripts/build-kernel.sh

iso: kernel rootfs keys
	@bash scripts/build-iso.sh

run: iso
	@bash scripts/run-qemu.sh

test: iso
	@python3 tests/package_test.py
	@python3 tests/update_test.py
	@python3 tests/qemu_boot_test.py
	@python3 tests/qemu_userland_test.py
	@python3 tests/qemu_m4_test.py
	@python3 tests/qemu_m5_test.py
	@python3 tests/qemu_m6a_test.py
	@python3 tests/qemu_m6b_m10_test.py
	@python3 tests/qemu_interaction_test.py
	@python3 tests/qemu_net_test.py
	@python3 tests/qemu_audio_runtime_test.py
	@python3 tests/qemu_lowend_test.py

test-package: updates
	@python3 tests/package_test.py

test-update: updates
	@python3 tests/update_test.py

test-userland: iso
	@python3 tests/qemu_userland_test.py

test-m4: iso
	@python3 tests/qemu_m4_test.py

test-m5: iso
	@python3 tests/qemu_m5_test.py

test-m6a: iso
	@python3 tests/qemu_m6a_test.py

test-m6b-m10: iso
	@python3 tests/qemu_m6b_m10_test.py

test-lowend: iso
	@python3 tests/qemu_lowend_test.py

test-interaction: iso
	@python3 tests/qemu_interaction_test.py

test-net: iso
	@python3 tests/qemu_net_test.py

test-audio-runtime: iso
	@python3 tests/qemu_audio_runtime_test.py

debug: iso
	@python3 tests/qemu_debug_test.py

clean:
	@bash scripts/clean.sh

# NEXORA OS - Phase 2 build entry points
# Run from an Ubuntu WSL2 terminal in the repository root.

SHELL := /bin/bash
.DEFAULT_GOAL := help

.PHONY: help doctor fetch keys init system rootfs kernel iso run test debug clean

help:
	@printf '%s\n' \
		'NEXORA OS - Phase 2 (M2) targets' \
		'' \
		'  make doctor   Check the WSL2 build/test environment' \
		'  make fetch    Download + verify the pinned Linux kernel source' \
		'  make keys     Generate the NEXORA development Secure Boot keys' \
		'  make init     Build stage 1 nexora-init and the tiny initramfs' \
		'  make system   Build the NEXORA system manager + service binaries' \
		'  make rootfs   Build the persistent ext4 NEXORA root filesystem image' \
		'  make kernel   Build the NEXORA Linux kernel (embeds stage 1 initramfs)' \
		'  make iso      Build signed UEFI ISO + unsigned companion ISO' \
		'  make run      Boot signed ISO in QEMU/OVMF Secure Boot' \
		'  make test     Secure Boot QEMU boot test (2 boots, unsigned negative)' \
		'  make debug    Secure Boot QEMU + GDB breakpoint verification' \
		'  make clean    Remove generated artifacts (keeps source cache)' \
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

rootfs:
	@bash scripts/build-rootfs.sh

kernel:
	@bash scripts/build-kernel.sh

iso: kernel rootfs keys
	@bash scripts/build-iso.sh

run: iso
	@bash scripts/run-qemu.sh

test: iso
	@python3 tests/qemu_boot_test.py

debug: iso
	@python3 tests/qemu_debug_test.py

clean:
	@bash scripts/clean.sh

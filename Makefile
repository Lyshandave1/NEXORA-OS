# NEXORA OS - Phase 1 build entry points
# Run from an Ubuntu WSL2 terminal in the repository root.

SHELL := /bin/bash
.DEFAULT_GOAL := help

.PHONY: help doctor fetch init kernel iso run test debug clean

help:
	@printf '%s\n' \
		'NEXORA OS - Phase 1 (M1) targets' \
		'' \
		'  make doctor   Check the WSL2 build/test environment' \
		'  make fetch    Download + verify the pinned Linux kernel source' \
		'  make init     Build nexora-init and the initramfs' \
		'  make kernel   Build the NEXORA Linux kernel (embeds initramfs)' \
		'  make iso      Build build/nexora.iso (UEFI bootable)' \
		'  make run      Boot the ISO in QEMU/OVMF (WSLg window if available)' \
		'  make test     Headless QEMU boot test + framebuffer screenshot' \
		'  make debug    QEMU + GDB breakpoint verification' \
		'  make clean    Remove generated artifacts (keeps source cache)' \
		'' \
		'First time in WSL2: bash scripts/setup-wsl.sh'

doctor:
	@bash scripts/doctor.sh

fetch:
	@bash scripts/fetch-kernel.sh

init:
	@bash scripts/build-init.sh

kernel:
	@bash scripts/build-kernel.sh

iso: kernel
	@bash scripts/build-iso.sh

run: iso
	@bash scripts/run-qemu.sh

test: iso
	@python3 tests/qemu_boot_test.py

debug: iso
	@python3 tests/qemu_debug_test.py

clean:
	@bash scripts/clean.sh

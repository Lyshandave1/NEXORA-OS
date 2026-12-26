#!/usr/bin/env python3
"""Automated QEMU Low-End & GPU-less Stress/Benchmark Test (512 MB RAM, 1 vCPU).

Verifies NEXORA OS runs smoothly on constrained, GPU-less x86_64 UEFI hardware:
  - 1 vCPU, 512 MB RAM, pure CPU software rendering (-device VGA, zero GPU accel)
  - Secure Boot OVMF enforced
  - Auto-activates Fast Lite Mode (lite=on) on <= 1 GB RAM (skips 3.68 MiB blur buffer)
  - Idle RAM strictly <= 96 MiB (98304 kB)
  - Smooth interactive Settings, Files, Calculator, Split View & Spotlight
  - Captures m8-lowend-512mb.png evidence
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from qemu_boot_test import (  # noqa: E402
    accel_args,
    detect_ovmf_secboot,
    make_secureboot_vars,
    qemu_executable,
    write_text,
)
from qemu_m6a_test import capture_png, run_qemu_stage  # noqa: E402
from qemu_userland_test import GuestConsole  # noqa: E402

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"
ROOTFS_DESKTOP = ARTIFACT_DIR / "nexora-rootfs.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"


def log(msg: str) -> None:
    print(f"[nexora-lowend] {msg}", flush=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DESKTOP)
    parser.add_argument(
        "--keys-dir", type=Path,
        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))),
    )
    args = parser.parse_args()

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()
    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-lowend-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    desktop_copy = temp_dir / "desktop-rootfs.ext4"
    started = time.monotonic()

    try:
        shutil.copyfile(args.rootfs, desktop_copy)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())

        log("Booting NEXORA OS on 512 MB RAM, 1 vCPU, pure CPU rendering (no GPU)")
        cmd = [
            qemu,
            "-name", "NEXORA OS Low-End 512MB 1-vCPU Test",
            "-machine", "q35",
            *accel_args(),
            "-m", "512",
            "-smp", "1",
            "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
            "-drive", f"if=pflash,format=raw,file={vars_fd}",
            "-drive", f"file={desktop_copy},if=none,id=nexora-root,format=raw,cache=writeback",
            "-device", "virtio-blk-pci,drive=nexora-root",
            "-cdrom", str(args.iso.resolve()),
            "-boot", "d",
            "-display", "none",
            "-device", "VGA,edid=on,xres=1280,yres=720",
            "-nic", "none",
            "-serial", f"unix:{serial_socket},server=on,wait=off",
            "-monitor", f"unix:{monitor_socket},server=on,wait=off",
        ]

        shot_info: dict[str, object] = {}

        def lowend_fn(g: GuestConsole) -> None:
            g.wait_for("nexora login: ", 120.0, "le:login")
            g.send_line("nexora", label="le:user")
            g.wait_for("Password: ", 30.0, "le:pass-prompt")
            g.send_line("nexora-user", secret=True, label="le:pass")
            g.wait_for("NEXORA-DESKTOP: compositor ready", 30.0, "le:ready")
            g.wait_for("lite=on", 10.0, "le:lite-auto-on")
            g.wait_for("NEXORA-DESKTOP: memory", 10.0, "le:mem")

            g.send_line("4", label="le:settings")
            g.wait_for("app=settings", 30.0, "le:settings-ok")
            g.send_line("mode light", label="le:light")
            g.wait_for("mode=light", 30.0, "le:light-ok")
            g.send_line("split calc", label="le:split")
            g.wait_for("SPLIT VIEW ACTIVE", 30.0, "le:split-ok")
            g.send_line("calc 128*4", label="le:calc")
            g.wait_for("CALC=512", 30.0, "le:calc-ok")
            g.send_line("spotlight settings", label="le:spotlight")
            g.wait_for("SPOTLIGHT RESULT", 30.0, "le:spotlight-ok")
            g.send_line("spotlight close", label="le:spotlight-close")
            g.wait_for("SPOTLIGHT CLOSED", 30.0, "le:spotlight-close-ok")
            time.sleep(0.1)
            shot_info.update(
                capture_png(monitor_socket, temp_dir, result_dir, "m8-lowend-512mb")
            )
            g.send_line("q", label="le:quit")
            g.wait_for("NEXORA-DESKTOP: exit", 30.0, "le:exit")

        serial_log, _ = run_qemu_stage(
            cmd, serial_socket, monitor_socket, temp_dir / "qemu-lowend.log", lowend_fn
        )
        write_text(result_dir / "m8-lowend-serial.log", serial_log)

        mem_m = re.search(
            r"NEXORA-DESKTOP: memory mem_total_kb=(\d+) mem_available_kb=(\d+) used_kb=(\d+)",
            serial_log,
        )
        if not mem_m:
            raise RuntimeError("missing NEXORA-DESKTOP: memory line")
        mem_total_kb = int(mem_m.group(1))
        used_kb = int(mem_m.group(3))
        if used_kb > 98304:
            raise RuntimeError(f"low-end idle RAM exceeded 96 MiB budget: {used_kb} kB")

        render_ms = [int(x) for x in re.findall(r"render_ms=(\d+)", serial_log)]
        max_ms = max(render_ms) if render_ms else 0
        if max_ms > 250:
            raise RuntimeError(f"low-end 1-vCPU render_ms exceeded 250 ms budget: {max_ms} ms")

        elapsed = round(time.monotonic() - started, 2)
        report = {
            "status": "PASS",
            "elapsed_s": elapsed,
            "vm_ram_mb": 512,
            "vm_cpus": 1,
            "gpu": "none (pure CPU software rendering)",
            "lite_mode": "auto -> on",
            "mem_total_kb": mem_total_kb,
            "idle_used_kb": used_kb,
            "render_ms": render_ms,
            "max_render_ms": max_ms,
            "screenshot": shot_info,
        }
        write_text(result_dir / "m8-lowend-test.json", json.dumps(report, indent=2) + "\n")
        log(
            f"PASS: 512 MB RAM / 1 vCPU / no-GPU verified in {elapsed}s "
            f"(idle={used_kb} kB <= 96 MiB, max_render={max_ms} ms, lite=on)"
        )
        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())

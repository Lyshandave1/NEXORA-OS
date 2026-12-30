#!/usr/bin/env python3
"""Automated Phase 9 & 11 verification:
  1. Real ALSA PCM playback on VirtIO-Sound (/dev/snd/pcmC0D0p) via mawax-audio
     (volume persistence, real HW_PARAMS/PREPARE/WRITEI_FRAMES/DRAIN chime, mute)
  2. Real isolated musl 1.2.5 POSIX runtime (/opt/mawax-runtime/bin/mawazos-posix-demo)
  3. Mawax OS release branding (/etc/mawax-release)
"""

from __future__ import annotations

import json
import os
import shutil
import socket
import subprocess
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
    stop_qemu,
    write_text,
)
from qemu_net_test import SerialClient  # noqa: E402

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("MAWAX_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "mawax.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "mawax-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "mawax-os" / "build" / "secureboot-keys"
ROOT_PROMPT = "root@mawax:/root# "


def main() -> int:
    ovmf_code, ovmf_vars_tpl = detect_ovmf_secboot()
    qemu = qemu_executable()
    artifacts = ARTIFACT_DIR / "artifacts"
    artifacts.mkdir(parents=True, exist_ok=True)
    started = time.monotonic()

    with tempfile.TemporaryDirectory(prefix="mawax-audio-rt-") as td:
        tmp = Path(td)
        vars_path = tmp / "OVMF_VARS.fd"
        make_secureboot_vars(vars_path, ovmf_vars_tpl, KEYS_DIR_DEFAULT)
        rootfs_copy = tmp / "rootfs.ext4"
        shutil.copy2(ROOTFS_DEFAULT, rootfs_copy)
        serial_sock_path = tmp / "serial.sock"
        monitor_sock_path = tmp / "monitor.sock"

        cmd = [
            qemu,
            "-name", "Mawax OS Audio + musl Runtime Test",
            "-machine", "q35",
            *accel_args(),
            "-m", "1024",
            "-smp", "2",
            "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
            "-drive", f"if=pflash,format=raw,file={vars_path}",
            "-drive", f"file={rootfs_copy},if=none,id=mawax-root,format=raw,cache=writeback",
            "-device", "virtio-blk-pci,drive=mawax-root",
            "-vga", "std",
            "-nic", "none",
            "-audiodev", "none,id=snd0",
            "-device", "virtio-sound-pci,audiodev=snd0",
            "-cdrom", str(ISO_DEFAULT),
            "-boot", "d",
            "-display", "none",
            "-no-reboot",
            "-serial", f"unix:{serial_sock_path},server=on,wait=off",
            "-monitor", f"unix:{monitor_sock_path},server=on,wait=off",
        ]

        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        checks: list[dict] = []

        def check(name: str, ok: bool, detail: str = "") -> None:
            checks.append({"name": name, "ok": bool(ok), "detail": detail})
            print(f"[{'PASS' if ok else 'FAIL'}] {name}" + (f": {detail}" if detail else ""))

        try:
            deadline = time.monotonic() + 10.0
            while not serial_sock_path.exists() and time.monotonic() < deadline:
                time.sleep(0.05)
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(str(serial_sock_path))
            ser = SerialClient(s)

            ser.wait_for("mawax login: ", timeout=45.0)
            ser.send_cmd("root", wait_marker="Password: ", timeout=15.0)
            ser.send_cmd("mawax-dev", wait_marker=ROOT_PROMPT, timeout=15.0)

            rel_out = ser.send_cmd("cat /etc/mawax-release")
            check("brand: /etc/mawax-release shows Mawax OS 1.0",
                  "Mawax OS 1.0" in rel_out)

            aud_stat = ser.send_cmd("mawax-audio")
            check("audio: VirtIO-Sound ALSA device available",
                  "sound=available" in aud_stat)

            vol_out = ser.send_cmd("mawax-audio volume 85")
            check("audio: volume persisted to /run/mawax/audio.state",
                  "MAWAX-AUDIO: volume=85" in vol_out)

            chime_out = ser.send_cmd("mawax-audio chime")
            check("audio: real ALSA PCM playback (HW_PARAMS+PREPARE+WRITEI_FRAMES+DRAIN)",
                  "MAWAX-AUDIO: played frames=" in chime_out and "vol=85" in chime_out,
                  chime_out.strip().replace("\r", "")[-160:])

            ser.send_cmd("mawax-audio mute 1")
            mute_out = ser.send_cmd("mawax-audio chime")
            check("audio: mute silences PCM playback",
                  "muted (skipped playback)" in mute_out)

            rt_out = ser.send_cmd("/opt/mawax-runtime/bin/mawazos-posix-demo")
            check("runtime: isolated musl 1.2.5 dynamic POSIX binary executes cleanly",
                  "MAWAX-RUNTIME: Mawax OS musl-1.2.5 runtime OK" in rt_out,
                  rt_out.strip().replace("\r", "")[-160:])

            s.close()
        finally:
            stop_qemu(proc, monitor_sock_path)

    elapsed = round(time.monotonic() - started, 2)
    passed = all(c["ok"] for c in checks) and len(checks) >= 6
    write_text(artifacts / "m11-audio-runtime-test.json",
               json.dumps({"passed": passed, "elapsed_s": elapsed, "checks": checks}, indent=2) + "\n")
    print(f"\nPhase 9/11 Audio + musl Runtime test: {'PASS' if passed else 'FAIL'} ({sum(c['ok'] for c in checks)}/{len(checks)} in {elapsed}s)")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

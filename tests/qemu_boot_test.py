#!/usr/bin/env python3
"""Automated Phase 1 (M1) boot test for NEXORA OS.

Boots build/nexora.iso under QEMU with OVMF, waits for the NEXORA startup
banner on the serial console, captures a framebuffer screenshot, verifies
that the display is not blank, and stores the evidence under build/artifacts/.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"

KERNEL_VERSION = "6.18.70"

SERIAL_EXPECTED = [
    "NEXORA OS",
    "Independent Linux-based Operating System",
    f"Kernel: Linux {KERNEL_VERSION} x86_64",
    "Init: nexora-init (PID 1)",
    "NEXORA SYSTEM READY",
]

SERIAL_FORBIDDEN = [
    "Kernel panic",
    "not syncing",
    "Failed to execute /init",
    "Initramfs unpacking failed",
    "end Kernel panic",
]


def log(message: str) -> None:
    print(f"[nexora-test] {message}", flush=True)


def detect_ovmf() -> tuple[str, str, str | None]:
    pflash_candidates = [
        ("/usr/share/OVMF/OVMF_CODE_4M.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
        ("/usr/share/OVMF/OVMF_CODE.fd", "/usr/share/OVMF/OVMF_VARS.fd"),
        ("/usr/share/ovmf/OVMF_CODE_4M.fd", "/usr/share/ovmf/OVMF_VARS_4M.fd"),
        ("/usr/share/ovmf/OVMF_CODE.fd", "/usr/share/ovmf/OVMF_VARS.fd"),
        ("/usr/share/edk2/x64/OVMF_CODE.4m.fd", "/usr/share/edk2/x64/OVMF_VARS.4m.fd"),
        ("/usr/share/edk2/x64/OVMF_CODE.fd", "/usr/share/edk2/x64/OVMF_VARS.fd"),
    ]
    for code, variables in pflash_candidates:
        if Path(code).is_file() and Path(variables).is_file():
            return ("pflash", code, variables)

    for combined in (
        "/usr/share/ovmf/OVMF.fd",
        "/usr/share/OVMF/OVMF.fd",
        "/usr/share/qemu/OVMF.fd",
        "/usr/share/edk2/x64/OVMF.fd",
    ):
        if Path(combined).is_file():
            return ("bios", combined, None)

    raise RuntimeError("OVMF firmware not found; install the 'ovmf' package")


def qemu_executable() -> str:
    for name in ("qemu-system-x86_64",):
        path = shutil.which(name)
        if path:
            return path
    raise RuntimeError("qemu-system-x86_64 not found; run scripts/setup-wsl.sh")


def accel_args() -> list[str]:
    override = os.environ.get("NEXORA_ACCEL")
    if override:
        if override == "kvm":
            return ["-accel", "kvm", "-cpu", "host"]
        return ["-accel", override, "-cpu", "max"]

    kvm = Path("/dev/kvm")
    if kvm.exists() and os.access(kvm, os.R_OK | os.W_OK):
        return ["-accel", "kvm", "-cpu", "host"]
    return ["-accel", "tcg,thread=multi", "-cpu", "max"]


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def png_chunk(kind: bytes, payload: bytes) -> bytes:
    return (
        struct.pack(">I", len(payload))
        + kind
        + payload
        + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)
    )


def parse_ppm(data: bytes) -> tuple[int, int, bytes]:
    if not data.startswith(b"P6"):
        raise ValueError("screendump is not a binary P6 PPM")

    pos = 2
    tokens: list[bytes] = []

    def next_token(index: int) -> tuple[bytes, int]:
        while True:
            while index < len(data) and data[index] in b" \t\r\n":
                index += 1
            if index < len(data) and data[index:index + 1] == b"#":
                newline = data.find(b"\n", index)
                index = len(data) if newline < 0 else newline + 1
                continue
            break
        start = index
        while index < len(data) and data[index] not in b" \t\r\n":
            index += 1
        return data[start:index], index

    for _ in range(3):
        token, pos = next_token(pos)
        tokens.append(token)

    width, height, maxval = (int(token) for token in tokens)
    if maxval != 255:
        raise ValueError(f"unsupported PPM maxval: {maxval}")

    # Exactly one whitespace character separates maxval from raster data.
    if pos >= len(data) or data[pos] not in b" \t\r\n":
        raise ValueError("malformed PPM header: missing raster separator")
    pos += 1

    expected = width * height * 3
    raster = data[pos:pos + expected]
    if len(raster) != expected:
        raise ValueError(f"truncated PPM raster: expected {expected}, got {len(raster)}")
    return width, height, raster


def ppm_to_png(width: int, height: int, raster: bytes) -> bytes:
    rows = bytearray()
    stride = width * 3
    for y in range(height):
        rows.append(0)  # PNG filter type 0 (None)
        rows.extend(raster[y * stride:(y + 1) * stride])

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", header)
        + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + png_chunk(b"IEND", b"")
    )


def screen_stats(width: int, height: int, raster: bytes) -> dict[str, int]:
    nonblack_pixels = 0
    bright_pixels = 0
    colors: set[tuple[int, int, int]] = set()
    total_pixels = width * height

    for offset in range(0, len(raster), 3):
        r, g, b = raster[offset], raster[offset + 1], raster[offset + 2]
        if r or g or b:
            nonblack_pixels += 1
            if max(r, g, b) >= 128:
                bright_pixels += 1
            if len(colors) < 4096:
                colors.add((r, g, b))

    return {
        "width": width,
        "height": height,
        "total_pixels": total_pixels,
        "nonblack_pixels": nonblack_pixels,
        "bright_pixels": bright_pixels,
        "sampled_colors": len(colors),
    }


def monitor_connect(socket_path: Path, timeout: float = 10.0) -> socket.socket:
    deadline = time.monotonic() + timeout
    last_error: OSError | None = None
    while time.monotonic() < deadline:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(1.0)
        try:
            sock.connect(str(socket_path))
            return sock
        except OSError as exc:
            last_error = exc
            sock.close()
            time.sleep(0.1)
    raise RuntimeError(f"could not connect to QEMU monitor: {last_error}")


def monitor_command(sock: socket.socket, command: str, wait: float = 1.0) -> bytes:
    sock.sendall(command.encode("ascii") + b"\n")
    sock.settimeout(0.2)
    data = b""
    deadline = time.monotonic() + wait
    while time.monotonic() < deadline:
        try:
            chunk = sock.recv(4096)
            if not chunk:
                break
            data += chunk
            if data.endswith(b"(qemu) "):
                break
        except socket.timeout:
            if data.endswith(b"(qemu) "):
                break
    return data


def read_serial(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def write_text(path: Path, text: str) -> None:
    path.write_text(text, encoding="utf-8", newline="\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--timeout", type=float, default=float(os.environ.get("NEXORA_TEST_TIMEOUT", "150")))
    parser.add_argument("--memory", type=int, default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    iso = args.iso.resolve()
    if not iso.is_file():
        log(f"FAIL: ISO not found: {iso}")
        return 2

    qemu = qemu_executable()
    ovmf_kind, ovmf_code, ovmf_vars_template = detect_ovmf()

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-qemu-"))
    serial_path = temp_dir / "serial.log"
    monitor_path = temp_dir / "monitor.sock"
    qemu_log_path = temp_dir / "qemu.log"
    screenshot_raw = temp_dir / "boot.ppm"

    cmd: list[str] = [
        qemu,
        "-name", "NEXORA OS Phase 1 test",
        "-machine", "q35",
        *accel_args(),
        "-m", str(args.memory),
        "-smp", str(args.cpus),
    ]

    try:
        if ovmf_kind == "pflash":
            assert ovmf_vars_template is not None
            vars_copy = temp_dir / "OVMF_VARS.fd"
            shutil.copyfile(ovmf_vars_template, vars_copy)
            cmd += [
                "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
                "-drive", f"if=pflash,format=raw,file={vars_copy}",
            ]
        else:
            cmd += ["-bios", ovmf_code]

        cmd += [
            "-vga", "std",
            "-nic", "none",
            "-cdrom", str(iso),
            "-boot", "d",
            "-display", "none",
            "-serial", f"file:{serial_path}",
            "-monitor", f"unix:{monitor_path},server=on,wait=off",
        ]

        log(f"Booting {iso.name} with OVMF ({ovmf_kind}), {args.memory} MB RAM, {args.cpus} vCPU")
        with qemu_log_path.open("wb") as qemu_log:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=qemu_log,
                stderr=subprocess.STDOUT,
            )

        serial_text = ""
        serial_ok = False
        screenshot_ok = False
        screen_width = screen_height = 0
        stats: dict[str, int] = {}
        failure_reasons: list[str] = []
        started = time.monotonic()
        deadline = started + args.timeout
        monitor: socket.socket | None = None
        raw_ppm: bytes | None = None

        try:
            while time.monotonic() < deadline:
                serial_text = read_serial(serial_path)
                if "NEXORA SYSTEM READY" in serial_text:
                    break
                if proc.poll() is not None:
                    break
                time.sleep(0.25)

            serial_text = read_serial(serial_path)
            serial_ok = all(line in serial_text for line in SERIAL_EXPECTED)
            for line in SERIAL_EXPECTED:
                if line not in serial_text:
                    failure_reasons.append(f"serial marker missing: {line!r}")
            for bad in SERIAL_FORBIDDEN:
                if bad in serial_text:
                    failure_reasons.append(f"forbidden kernel failure text in serial log: {bad!r}")
            if "NEXORA SYSTEM READY" not in serial_text and proc.poll() is None:
                failure_reasons.append(f"timed out after {args.timeout:.0f}s waiting for serial readiness")

            if serial_ok:
                # Let QEMU finish flushing the framebuffer/console before capture.
                time.sleep(0.75)
                monitor = monitor_connect(monitor_path)
                monitor_command(monitor, f"screendump {screenshot_raw}", wait=1.0)

                deadline_ppm = time.monotonic() + 8.0
                while time.monotonic() < deadline_ppm:
                    if screenshot_raw.is_file() and screenshot_raw.stat().st_size > 0:
                        break
                    time.sleep(0.1)

                if screenshot_raw.is_file() and screenshot_raw.stat().st_size > 0:
                    raw_ppm = screenshot_raw.read_bytes()
                    screen_width, screen_height, raster = parse_ppm(raw_ppm)
                    stats = screen_stats(screen_width, screen_height, raster)
                    screenshot_ok = stats["nonblack_pixels"] >= 100 and stats["bright_pixels"] >= 100
                    if not screenshot_ok:
                        failure_reasons.append(
                            "framebuffer screenshot looks blank (nonblack="
                            f"{stats['nonblack_pixels']}, bright={stats['bright_pixels']})"
                        )
                else:
                    failure_reasons.append("QEMU screendump did not produce a framebuffer image")

            elapsed = time.monotonic() - started

            # Persist evidence for humans and CI.
            write_text(result_dir / "m1-serial.log", serial_text)
            qemu_log_text = qemu_log_path.read_text(encoding="utf-8", errors="replace") if qemu_log_path.exists() else ""
            write_text(result_dir / "m1-qemu.log", qemu_log_text)
            if raw_ppm is not None:
                width, height, raster = parse_ppm(raw_ppm)
                (result_dir / "m1-boot.png").write_bytes(ppm_to_png(width, height, raster))

            passed = serial_ok and screenshot_ok and not failure_reasons
            summary = {
                "test": "NEXORA OS Phase 1 M1 boot",
                "passed": passed,
                "elapsed_seconds": round(elapsed, 2),
                "iso": str(iso),
                "iso_sha256": sha256_file(iso),
                "qemu_memory_mb": args.memory,
                "qemu_cpus": args.cpus,
                "serial_checks": {line: (line in serial_text) for line in SERIAL_EXPECTED},
                "framebuffer": stats,
                "failure_reasons": failure_reasons,
            }
            write_text(result_dir / "m1-boot-test.json", json.dumps(summary, indent=2) + "\n")

            log("")
            log("Serial console output:")
            log("-" * 60)
            for line in serial_text.splitlines():
                log(f"  {line}")
            log("-" * 60)
            if stats:
                log(
                    "Framebuffer: "
                    f"{stats['width']}x{stats['height']}, "
                    f"nonblack pixels={stats['nonblack_pixels']}, "
                    f"bright pixels={stats['bright_pixels']}"
                )
            log(f"Evidence: {result_dir / 'm1-boot.png'}")
            log(f"          {result_dir / 'm1-serial.log'}")
            log(f"          {result_dir / 'm1-boot-test.json'}")

            if passed:
                log(f"PASS: M1 boot verified in {elapsed:.1f}s")
                return 0

            log("FAIL: M1 boot verification failed")
            for reason in failure_reasons:
                log(f"  - {reason}")
            if not serial_text and proc.poll() is not None:
                log(f"QEMU exited early with code {proc.returncode}")
            if qemu_log_text.strip():
                log("QEMU log (tail):")
                for line in qemu_log_text.splitlines()[-15:]:
                    log(f"  {line}")
            return 1
        finally:
            if monitor is not None:
                try:
                    monitor_command(monitor, "quit", wait=0.3)
                except OSError:
                    pass
                try:
                    monitor.close()
                except OSError:
                    pass
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001 - test CLI should report a clean failure
        log(f"FAIL: {exc}")
        sys.exit(1)

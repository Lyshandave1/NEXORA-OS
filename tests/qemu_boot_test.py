#!/usr/bin/env python3
"""Automated Phase 2 (M2) boot test for NEXORA OS.

Verifies, under QEMU with OVMF Secure Boot enabled and NEXORA development
keys enrolled (PK/KEK/db):

1. Signed ISO boots through Secure Boot into the NEXORA stage 1 initramfs.
2. Stage 1 mounts the persistent ext4 root filesystem from virtio-blk
   (/dev/vda) and switch-roots into the NEXORA system manager.
3. The system manager runs a oneshot boot-report service and daemon services
   (heartbeat + a supervision probe that exits once and is restarted).
4. The boot report observes Secure Boot active, integrity lockdown active,
   ext4 root, and boot-count=1 on the first boot.
5. The framebuffer shows the NEXORA banner (screenshot captured as PNG).
6. A second boot of the same root filesystem reports boot-count=2, proving
   persistent writable root storage across reboots.
7. The unsigned companion ISO is rejected by OVMF Secure Boot (access denied)
   and never reaches NEXORA userspace.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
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
UNSIGNED_ISO_DEFAULT = ARTIFACT_DIR / "nexora-unsigned.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "nexora-rootfs.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"

KERNEL_VERSION = "6.18.70"

PK_GUID = "4e45584f-5241-0001-0001-000000000001"
KEK_GUID = "4e45584f-5241-0002-0002-000000000002"
DB_GUID = "4e45584f-5241-0003-0003-000000000003"

COMMON_EXPECTED = [
    "NEXORA OS",
    "Independent Linux-based Operating System",
    f"Kernel: Linux {KERNEL_VERSION} x86_64",
    "Init: nexora-init (PID 1, system manager)",
    "nexora-init[stage1]: mounted ext4 root /dev/vda",
    "nexora-init[stage1]: switching to /sbin/nexora-init (system manager)",
    f"NEXORA-BOOT-REPORT: kernel=Linux {KERNEL_VERSION} x86_64",
    "NEXORA-BOOT-REPORT: root=/dev/vda fstype=ext4",
    "NEXORA-BOOT-REPORT: secure-boot=1",
    "NEXORA-BOOT-REPORT: lockdown=integrity",
    "NEXORA-HEARTBEAT: started pid=",
    "nexora-init: daemon heartbeat running pid=",
    "NEXORA-RESTART-PROBE: start attempt=1",
    "nexora-init: service restart-probe exited status=0",
    "nexora-init: restarting daemon restart-probe",
    "NEXORA-RESTART-PROBE: start attempt=2",
    "NEXORA-RESTART-PROBE: running stable after supervisor restart",
    "NEXORA SYSTEM READY",
]

BOOT1_EXPECTED = COMMON_EXPECTED[:] + ["NEXORA-BOOT-REPORT: boot-count=1"]
BOOT2_EXPECTED = COMMON_EXPECTED[:] + ["NEXORA-BOOT-REPORT: boot-count=2"]

SERIAL_FORBIDDEN = [
    "Kernel panic",
    "not syncing",
    "Failed to execute /init",
    "Initramfs unpacking failed",
    "end Kernel panic",
    "NEXORA BOOT FAILED",
    "nexora-init: ERROR",
]


def log(message: str) -> None:
    print(f"[nexora-test] {message}", flush=True)


def detect_ovmf_secboot() -> tuple[str, str]:
    pairs = [
        ("/usr/share/OVMF/OVMF_CODE_4M.secboot.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
        ("/usr/share/OVMF/OVMF_CODE_4M.ms.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
        ("/usr/share/ovmf/OVMF_CODE_4M.secboot.fd", "/usr/share/ovmf/OVMF_VARS_4M.fd"),
        ("/usr/share/ovmf/OVMF_CODE_4M.ms.fd", "/usr/share/ovmf/OVMF_VARS_4M.fd"),
        ("/usr/share/OVMF/OVMF_CODE.secboot.fd", "/usr/share/OVMF/OVMF_VARS.fd"),
        ("/usr/share/ovmf/OVMF_CODE.secboot.fd", "/usr/share/ovmf/OVMF_VARS.fd"),
        ("/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd", "/usr/share/edk2/x64/OVMF_VARS.4m.fd"),
        ("/usr/share/edk2/x64/OVMF_CODE.secboot.fd", "/usr/share/edk2/x64/OVMF_VARS.fd"),
    ]
    for code, variables in pairs:
        if Path(code).is_file() and Path(variables).is_file():
            return code, variables
    raise RuntimeError("Secure Boot OVMF firmware not found; install the 'ovmf' package")


def qemu_executable() -> str:
    path = shutil.which("qemu-system-x86_64")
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


def make_secureboot_vars(vars_path: Path, vars_template: Path, keys_dir: Path) -> None:
    virt_fw_vars = shutil.which("virt-fw-vars")
    if not virt_fw_vars:
        raise RuntimeError("virt-fw-vars not found; run scripts/setup-wsl.sh")
    for name in ("pk.crt", "kek.crt", "db.crt"):
        if not (keys_dir / name).is_file():
            raise RuntimeError(f"Secure Boot key missing: {keys_dir / name} (run: make keys)")

    run = subprocess.run(
        [
            virt_fw_vars,
            "--input", str(vars_template),
            "--output", str(vars_path),
            "--set-pk", PK_GUID, str(keys_dir / "pk.crt"),
            "--add-kek", KEK_GUID, str(keys_dir / "kek.crt"),
            "--add-db", DB_GUID, str(keys_dir / "db.crt"),
            "--secure-boot",
        ],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        check=False,
    )
    if run.returncode != 0 or not vars_path.is_file():
        raise RuntimeError(f"virt-fw-vars failed to build Secure Boot vars:\n{run.stdout}")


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


def qemu_machine_cmd(
    qemu: str,
    name: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    iso: Path,
    serial_path: Path,
    monitor_path: Path,
    rootfs_path: Path | None = None,
) -> list[str]:
    cmd: list[str] = [
        qemu,
        "-name", name,
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
    ]
    if rootfs_path is not None:
        cmd += [
            "-drive", f"file={rootfs_path},if=none,id=nexora-root,format=raw,cache=writeback",
            "-device", "virtio-blk-pci,drive=nexora-root",
        ]
    cmd += [
        "-vga", "std",
        "-nic", "none",
        "-cdrom", str(iso),
        "-boot", "d",
        "-display", "none",
        "-serial", f"file:{serial_path}",
        "-monitor", f"unix:{monitor_path},server=on,wait=off",
    ]
    return cmd


def stop_qemu(proc: subprocess.Popen[bytes], monitor_path: Path) -> None:
    if proc.poll() is None:
        try:
            monitor = monitor_connect(monitor_path, timeout=2.0)
            try:
                monitor_command(monitor, "quit", wait=0.3)
            finally:
                monitor.close()
        except OSError:
            pass
        except RuntimeError:
            pass
        try:
            proc.wait(timeout=8)
        except subprocess.TimeoutExpired:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)


def boot_signed(
    qemu: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    iso: Path,
    rootfs_copy: Path,
    expected: list[str],
    timeout: float,
    capture_screenshot: Path | None,
    label: str,
) -> dict:
    temp_dir = Path(tempfile.mkdtemp(prefix=f"nexora-{label}-"))
    serial_path = temp_dir / "serial.log"
    monitor_path = temp_dir / "monitor.sock"
    qemu_log_path = temp_dir / "qemu.log"
    screenshot_raw = temp_dir / "boot.ppm"

    cmd = qemu_machine_cmd(
        qemu, f"NEXORA OS Phase 2 {label}", memory, cpus,
        ovmf_code, vars_fd, iso, serial_path, monitor_path, rootfs_copy,
    )

    log(f"[{label}] Booting {iso.name} with Secure Boot OVMF, {memory} MB RAM, {cpus} vCPU")
    proc: subprocess.Popen[bytes] | None = None
    failure_reasons: list[str] = []
    stats: dict[str, int] = {}
    screenshot_ok = False
    started = time.monotonic()
    elapsed = 0.0
    try:
        with qemu_log_path.open("wb") as qemu_log:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=qemu_log,
                stderr=subprocess.STDOUT,
            )

            deadline = started + timeout
            serial_text = ""
            while time.monotonic() < deadline:
                serial_text = read_serial(serial_path)
                if "NEXORA SYSTEM READY" in serial_text:
                    elapsed = time.monotonic() - started
                    break
                if proc.poll() is not None:
                    break
                time.sleep(0.25)

            serial_text = read_serial(serial_path)
            if "NEXORA SYSTEM READY" in serial_text:
                elapsed = elapsed or (time.monotonic() - started)
                # Daemon services start concurrently and the supervision probe
                # exits/restarts shortly after READY. Wait for its final marker
                # so service lifecycle assertions are deterministic.
                settle_deadline = time.monotonic() + 5.0
                while time.monotonic() < settle_deadline:
                    serial_text = read_serial(serial_path)
                    if "NEXORA-RESTART-PROBE: running stable after supervisor restart" in serial_text:
                        break
                    time.sleep(0.1)
            elif proc.poll() is not None:
                failure_reasons.append(f"QEMU exited early with code {proc.returncode}")
            else:
                failure_reasons.append(f"timed out after {timeout:.0f}s waiting for NEXORA SYSTEM READY")

            for marker in expected:
                if marker not in serial_text:
                    failure_reasons.append(f"serial marker missing: {marker!r}")
            for bad in SERIAL_FORBIDDEN:
                if bad in serial_text:
                    failure_reasons.append(f"forbidden kernel/init failure text in serial log: {bad!r}")

            if "NEXORA SYSTEM READY" in serial_text:
                # Let the console flush, then optionally capture the framebuffer.
                time.sleep(0.75)
                if capture_screenshot is not None:
                    monitor_reply = ""
                    try:
                        monitor = monitor_connect(monitor_path)
                        try:
                            # Drain the greeting/prompt so the screendump command
                            # is not raced with the monitor's initial output.
                            time.sleep(0.15)
                            monitor.settimeout(0.2)
                            try:
                                monitor.recv(4096)
                            except socket.timeout:
                                pass
                            for _ in range(3):
                                monitor_reply = monitor_command(
                                    monitor, f"screendump {screenshot_raw}", wait=1.0
                                ).decode("utf-8", errors="replace")
                                attempt_deadline = time.monotonic() + 2.0
                                while time.monotonic() < attempt_deadline:
                                    if screenshot_raw.is_file() and screenshot_raw.stat().st_size > 0:
                                        break
                                    time.sleep(0.1)
                                if screenshot_raw.is_file() and screenshot_raw.stat().st_size > 0:
                                    break
                        finally:
                            monitor.close()
                        if screenshot_raw.is_file() and screenshot_raw.stat().st_size > 0:
                            raw_ppm = screenshot_raw.read_bytes()
                            width, height, raster = parse_ppm(raw_ppm)
                            stats = screen_stats(width, height, raster)
                            screenshot_ok = (
                                stats["nonblack_pixels"] >= 100 and stats["bright_pixels"] >= 100
                            )
                            (capture_screenshot).write_bytes(ppm_to_png(width, height, raster))
                            if not screenshot_ok:
                                failure_reasons.append(
                                    "framebuffer screenshot looks blank (nonblack="
                                    f"{stats['nonblack_pixels']}, bright={stats['bright_pixels']})"
                                )
                        else:
                            failure_reasons.append(
                                "QEMU screendump did not produce a framebuffer image "
                                f"(monitor reply: {monitor_reply.strip()[-200:]!r})"
                            )
                    except Exception as exc:  # noqa: BLE001 - record screenshot failure as test failure
                        failure_reasons.append(f"framebuffer capture failed: {exc}")

        qemu_log_text = qemu_log_path.read_text(encoding="utf-8", errors="replace") if qemu_log_path.exists() else ""
        # Re-read serial after capture/settle before stopping QEMU.
        if proc is not None:
            stop_qemu(proc, monitor_path)
        serial_text = read_serial(serial_path)

        checks = {marker: (marker in serial_text) for marker in expected}
        # Final scan after QEMU shutdown can only add evidence.
        for marker in expected:
            if not checks[marker] and marker not in [f for f in failure_reasons]:
                pass

        result = {
            "label": label,
            "elapsed_seconds": round(elapsed, 2),
            "serial_markers": checks,
            "serial_text": serial_text,
            "qemu_log": qemu_log_text,
            "framebuffer": stats,
            "screenshot_ok": screenshot_ok if capture_screenshot is not None else None,
            "failure_reasons": failure_reasons,
        }
        return result
    finally:
        if proc is not None:
            stop_qemu(proc, monitor_path)
        shutil.rmtree(temp_dir, ignore_errors=True)


def boot_unsigned_negative(
    qemu: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    iso: Path,
    timeout: float,
) -> dict:
    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-secureboot-neg-"))
    serial_path = temp_dir / "serial.log"
    monitor_path = temp_dir / "monitor.sock"
    qemu_log_path = temp_dir / "qemu.log"

    cmd = qemu_machine_cmd(
        qemu, "NEXORA OS Phase 2 Secure Boot negative", memory, cpus,
        ovmf_code, vars_fd, iso, serial_path, monitor_path, None,
    )

    log(f"[sb-negative] Booting unsigned ISO under Secure Boot (expect firmware rejection)")
    started = time.monotonic()
    proc: subprocess.Popen[bytes] | None = None
    try:
        with qemu_log_path.open("wb") as qemu_log:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=qemu_log,
                stderr=subprocess.STDOUT,
            )
            deadline = started + timeout
            serial_text = ""
            while time.monotonic() < deadline:
                serial_text = read_serial(serial_path)
                if any(marker in serial_text for marker in (
                    "Access Denied", "Security Violation", "No bootable option",
                    "NEXORA SYSTEM READY",
                )):
                    break
                if proc.poll() is not None:
                    break
                time.sleep(0.2)

            time.sleep(0.2)
            serial_text = read_serial(serial_path)
            elapsed = time.monotonic() - started
            rejected = any(marker in serial_text for marker in (
                "Access Denied", "Security Violation", "No bootable option",
            ))
            nexora_started = ("NEXORA OS" in serial_text or "NEXORA SYSTEM READY" in serial_text)
            failure_reasons: list[str] = []
            if not rejected:
                failure_reasons.append(
                    "unsigned ISO was not rejected by OVMF Secure Boot "
                    "(no Access Denied / Security Violation / No bootable option)"
                )
            if nexora_started:
                failure_reasons.append("unsigned ISO reached NEXORA output despite Secure Boot")
            return {
                "elapsed_seconds": round(elapsed, 2),
                "rejected": rejected,
                "nexora_started": nexora_started,
                "serial_text": serial_text,
                "failure_reasons": failure_reasons,
            }
    finally:
        if proc is not None:
            stop_qemu(proc, monitor_path)
        shutil.rmtree(temp_dir, ignore_errors=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--unsigned-iso", type=Path, default=UNSIGNED_ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DEFAULT)
    parser.add_argument("--keys-dir", type=Path,
                        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))))
    parser.add_argument("--timeout", type=float,
                        default=float(os.environ.get("NEXORA_TEST_TIMEOUT", "150")))
    parser.add_argument("--negative-timeout", type=float,
                        default=float(os.environ.get("NEXORA_TEST_NEG_TIMEOUT", "25")))
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    for label, path in (
        ("signed ISO", args.iso),
        ("unsigned ISO", args.unsigned_iso),
        ("rootfs image", args.rootfs),
    ):
        if not path.is_file():
            log(f"FAIL: {label} not found: {path}")
            return 2

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)

    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()
    keys_dir = args.keys_dir.resolve()
    unsigned_iso_sha256 = sha256_file(args.unsigned_iso)
    rootfs_sha256_artifact = sha256_file(args.rootfs)

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-m2-"))
    failure_reasons: list[str] = []
    try:
        vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), keys_dir)

        # Each test run gets a private root filesystem copy; both signed boots
        # use the same copy to prove persistence across reboots.
        rootfs_copy = temp_dir / "rootfs.ext4"
        shutil.copyfile(args.rootfs, rootfs_copy)

        overall_started = time.monotonic()
        boot1 = boot_signed(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd, args.iso.resolve(),
            rootfs_copy, BOOT1_EXPECTED, args.timeout,
            result_dir / "m2-boot.png", "boot1",
        )
        boot2 = boot_signed(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd, args.iso.resolve(),
            rootfs_copy, BOOT2_EXPECTED, args.timeout, None, "boot2",
        )
        negative = boot_unsigned_negative(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.unsigned_iso.resolve(), args.negative_timeout,
        )
        elapsed = time.monotonic() - overall_started

        failure_reasons += [f"boot1: {r}" for r in boot1["failure_reasons"]]
        failure_reasons += [f"boot2: {r}" for r in boot2["failure_reasons"]]
        failure_reasons += [f"secure-boot-negative: {r}" for r in negative["failure_reasons"]]

        # Persist evidence for humans and CI.
        write_text(result_dir / "m2-serial-boot1.log", boot1["serial_text"])
        write_text(result_dir / "m2-serial-boot2.log", boot2["serial_text"])
        write_text(result_dir / "m2-serial-unsigned.log", negative["serial_text"])
        write_text(result_dir / "m2-qemu-boot1.log", boot1["qemu_log"])
        write_text(result_dir / "m2-qemu-boot2.log", boot2["qemu_log"])

        passed = not failure_reasons
        summary = {
            "test": "NEXORA OS Phase 2 M2 boot, Secure Boot + persistent rootfs + services",
            "passed": passed,
            "elapsed_seconds": round(elapsed, 2),
            "iso": str(args.iso.resolve()),
            "iso_sha256": sha256_file(args.iso),
            "unsigned_iso": str(args.unsigned_iso.resolve()),
            "unsigned_iso_sha256": unsigned_iso_sha256,
            "rootfs": str(args.rootfs.resolve()),
            "rootfs_sha256": rootfs_sha256_artifact,
            "qemu_memory_mb": args.memory,
            "qemu_cpus": args.cpus,
            "secure_boot": {
                "ovmf_code": ovmf_code,
                "pk_kek_db": "NEXORA development keys enrolled in per-run OVMF vars",
            },
            "boot1": {
                "elapsed_seconds": boot1["elapsed_seconds"],
                "serial_markers": boot1["serial_markers"],
                "framebuffer": boot1["framebuffer"],
                "screenshot_ok": boot1["screenshot_ok"],
            },
            "boot2": {
                "elapsed_seconds": boot2["elapsed_seconds"],
                "serial_markers": boot2["serial_markers"],
            },
            "secure_boot_negative": {
                "elapsed_seconds": negative["elapsed_seconds"],
                "rejected": negative["rejected"],
                "nexora_started": negative["nexora_started"],
            },
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m2-boot-test.json", json.dumps(summary, indent=2) + "\n")

        log("")
        log("Boot 1 serial console output:")
        log("-" * 60)
        for line in boot1["serial_text"].splitlines():
            log(f"  {line}")
        log("-" * 60)
        log("Boot 2 key lines:")
        for line in boot2["serial_text"].splitlines():
            if ("NEXORA-BOOT-REPORT" in line or "NEXORA-RESTART-PROBE" in line
                    or "NEXORA SYSTEM READY" in line or "restarting daemon" in line):
                log(f"  {line}")
        log("Secure Boot negative (unsigned ISO) firmware output:")
        for line in negative["serial_text"].splitlines():
            if any(key in line for key in ("BdsDxe", "Access Denied", "Security Violation", "No bootable")):
                log(f"  {line}")
        log("-" * 60)
        if boot1["framebuffer"]:
            st = boot1["framebuffer"]
            log(
                f"Framebuffer: {st['width']}x{st['height']}, "
                f"nonblack pixels={st['nonblack_pixels']}, "
                f"bright pixels={st['bright_pixels']}"
            )
        log(f"Evidence: {result_dir / 'm2-boot.png'}")
        log(f"          {result_dir / 'm2-boot-test.json'}")
        log(f"          {result_dir / 'm2-serial-boot1.log'}")
        log(f"          {result_dir / 'm2-serial-boot2.log'}")
        log(f"          {result_dir / 'm2-serial-unsigned.log'}")

        if passed:
            log(
                f"PASS: M2 Secure Boot, persistent rootfs (2 boots), services and "
                f"unsigned rejection verified in {elapsed:.1f}s"
            )
            return 0

        log("FAIL: M2 boot verification failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        return 1
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001 - test CLI should report a clean failure
        log(f"FAIL: {exc}")
        sys.exit(1)

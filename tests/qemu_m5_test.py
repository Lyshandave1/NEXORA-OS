#!/usr/bin/env python3
"""Automated Phase 5 (M5) graphical desktop test for NEXORA OS.

Boots the signed NEXORA ISO under OVMF Secure Boot with a copy of the default
(desktop-session) root filesystem attached and drivable serial/monitor sockets:

1. Verifies the NEXORA system manager, Secure Boot and integrity lockdown
   markers, then the software-rendered graphical boot splash
   (`/usr/libexec/nexora-splash`) writing directly to /dev/fb0.
2. Captures the framebuffer through the QEMU monitor and checks the splash,
   graphical login screen, login error state, desktop shell and app views at
   1280x720. Screenshots are stored as PNG evidence.
3. Drives the graphical login over the serial console: wrong password is
   rejected (rendered error state, password never echoed), correct Argon2id
   password logs in as the unprivileged uid 1000 account and launches
   /usr/bin/nexora-desktop with the framebuffer inherited as fd 3.
4. Exercises the desktop shell/compositor commands: built-in apps (welcome,
   files, terminal, settings, about), close window, teal->violet theme change,
   unknown command handling and quit; verifies every command re-renders and
   logs frame/theme/render timing.
5. Quitting returns to a restarted login service; the second login screen is
   pixel-identical to the first (deterministic software rendering).
6. Checks lightweight budgets/benchmarks: guest idle memory (from
   /proc/meminfo, budget <= 512 MB used), frame render times, ISO size
   (<= 2 GB) and QEMU 1280x720 software rendering on 2 vCPU / 2048 MB.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from qemu_boot_test import (  # noqa: E402 - reuse verified Phase 2 helpers
    accel_args,
    detect_ovmf_secboot,
    make_secureboot_vars,
    monitor_command,
    monitor_connect,
    parse_ppm,
    ppm_to_png,
    qemu_executable,
    screen_stats,
    sha256_file,
    stop_qemu,
    write_text,
)
from qemu_userland_test import GuestConsole, connect_serial  # noqa: E402

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "nexora-rootfs.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"

TEST_USER = "nexora"
TEST_PASSWORD = "nexora-user"
WRONG_PASSWORD = "phase5-wrong-secret"
MEMORY_BUDGET_KB = 512 * 1024
MAX_FRAME_RENDER_MS = 1000
ISO_BUDGET_BYTES = 2 * 1024 * 1024 * 1024

TEAL_ACCENT = (0x2D, 0xD4, 0xBF)
VIOLET_ACCENT = (0xF4, 0x72, 0xB6)


def log(message: str) -> None:
    print(f"[nexora-m5] {message}", flush=True)


def qemu_cmd(
    qemu: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    iso: Path,
    rootfs_copy: Path,
    serial_socket: Path,
    monitor_socket: Path,
) -> list[str]:
    return [
        qemu,
        "-name", "NEXORA OS Phase 5 desktop",
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs_copy},if=none,id=nexora-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=nexora-root",
        # Request exactly the Phase 5 target resolution via EDID.
        "-device", "VGA,edid=on,xres=1280,yres=720",
        "-nic", "none",
        "-cdrom", str(iso),
        "-boot", "d",
        "-display", "none",
        "-serial", f"unix:{serial_socket},server=on,wait=off",
        "-monitor", f"unix:{monitor_socket},server=on,wait=off",
    ]


def pixel_at(raster: bytes, width: int, x: int, y: int) -> tuple[int, int, int]:
    offset = (y * width + x) * 3
    return raster[offset], raster[offset + 1], raster[offset + 2]


class M5Driver:
    def __init__(self, guest: GuestConsole, monitor_socket: Path,
                 result_dir: Path, tmp_dir: Path) -> None:
        self.g = guest
        self.monitor_socket = monitor_socket
        self.result_dir = result_dir
        self.tmp_dir = tmp_dir
        self.shots: dict[str, dict[str, object]] = {}
        self.rasters: dict[str, bytes] = {}

    def expect(self, marker: str, label: str, timeout: float = 30.0) -> str:
        return self.g.wait_for(marker, timeout, label)

    def send(self, line: str, label: str, *, secret: bool = False) -> None:
        self.g.send_line(line, secret=secret, label=label)

    def capture(self, name: str, filename: str) -> dict[str, object]:
        ppm = self.tmp_dir / filename
        last_reply = b""
        for _ in range(5):
            try:
                ppm.unlink()
            except FileNotFoundError:
                pass
            monitor = monitor_connect(self.monitor_socket, 5.0)
            try:
                time.sleep(0.15)
                monitor.settimeout(0.2)
                try:
                    monitor.recv(4096)
                except socket.timeout:
                    pass
                last_reply = monitor_command(monitor, f"screendump {ppm}", wait=1.0)
                deadline = time.monotonic() + 2.0
                while time.monotonic() < deadline:
                    if ppm.is_file() and ppm.stat().st_size > 0:
                        break
                    time.sleep(0.05)
            finally:
                monitor.close()
            if ppm.is_file() and ppm.stat().st_size > 0:
                width, height, raster = parse_ppm(ppm.read_bytes())
                stats = screen_stats(width, height, raster)
                png_path = self.result_dir / filename.replace(".ppm", ".png")
                png_path.write_bytes(ppm_to_png(width, height, raster))
                digest = hashlib.sha256(raster).hexdigest()
                shot: dict[str, object] = {
                    "name": name,
                    "file": png_path.name,
                    "width": width,
                    "height": height,
                    "raster_sha256": digest,
                    "stats": stats,
                }
                self.shots[name] = shot
                self.rasters[name] = raster
                return shot
        raise RuntimeError(f"QEMU screendump failed for {name}: {last_reply!r}")


def run_session(d: M5Driver, marker_timeout: float, timings: dict[str, float]) -> None:
    # --- Boot, Secure Boot, splash ------------------------------------------
    d.expect("NEXORA-BOOT-REPORT: secure-boot=1", "boot:secure-boot", 120.0)
    d.expect("NEXORA-BOOT-REPORT: lockdown=integrity", "boot:lockdown")
    d.expect("nexora-init: starting oneshot splash", "boot:splash-start")
    d.expect(
        "NEXORA-SPLASH: rendered width=1280 height=720 bpp=32 logical=1280x720 render_ms=",
        "splash:rendered",
        marker_timeout,
    )
    timings["splash_ready_seconds"] = time.monotonic() - timings["_start"]
    d.capture("splash", "m5-splash.ppm")
    d.expect("nexora-init: service splash exited status=0", "splash:service-ok")

    # --- Graphical login screen --------------------------------------------
    d.expect("NEXORA-GUI: screen stage=credentials", "login:credentials", marker_timeout)
    d.capture("login", "m5-login.ppm")
    d.expect("NEXORA-LOGIN: ready", "login:ready")
    d.expect("nexora login: ", "login:prompt1")

    # --- Wrong password: rendered error state, secret not echoed -----------
    d.send(TEST_USER, "login:user1")
    d.expect("NEXORA-GUI: screen stage=password", "login:password-stage")
    d.expect("Password: ", "login:password-prompt1")
    d.send(WRONG_PASSWORD, "login:wrong-password", secret=True)
    d.expect("NEXORA-GUI: screen stage=error", "login:error-screen", marker_timeout)
    d.capture("login-error", "m5-login-error.ppm")
    d.expect(f"NEXORA-AUTH: login failed user={TEST_USER}", "auth:failed")
    d.expect("Login incorrect", "auth:incorrect-message")
    d.expect("nexora login: ", "login:prompt2")

    # --- Correct password: Argon2id auth, uid 1000, desktop session ---------
    d.send(TEST_USER, "login:user2")
    d.expect("NEXORA-GUI: screen stage=password", "login:password-stage2")
    d.expect("Password: ", "login:password-prompt2")
    d.send(TEST_PASSWORD, "login:password", secret=True)
    d.expect("NEXORA-GUI: screen stage=verifying", "login:verifying")
    d.expect("NEXORA-GUI: screen stage=granted", "login:granted", marker_timeout)
    d.expect(
        "NEXORA-AUTH: login ok user=nexora uid=1000 gid=1000 session=desktop",
        "auth:desktop-ok",
    )
    d.expect("NEXORA-DESKTOP: compositor ready", "desktop:ready", marker_timeout)
    d.expect("NEXORA-DESKTOP: memory mem_total_kb=", "desktop:memory")
    timings["desktop_ready_seconds"] = time.monotonic() - timings["_start"]
    time.sleep(0.15)
    d.capture("desktop-welcome", "m5-desktop-welcome.ppm")

    # --- Desktop shell / compositor commands --------------------------------
    d.send("2", "desktop:cmd-files")
    d.expect("NEXORA-DESKTOP: draw frame=2 app=files theme=teal", "desktop:files")
    time.sleep(0.08)
    d.capture("desktop-files", "m5-desktop-files.ppm")

    d.send("3", "desktop:cmd-terminal")
    d.expect("NEXORA-DESKTOP: draw frame=3 app=terminal theme=teal", "desktop:terminal")
    time.sleep(0.08)
    d.capture("desktop-terminal", "m5-desktop-terminal.ppm")

    d.send("4", "desktop:cmd-settings")
    d.expect("NEXORA-DESKTOP: draw frame=4 app=settings theme=teal", "desktop:settings")
    time.sleep(0.08)
    d.capture("desktop-settings", "m5-desktop-settings.ppm")

    d.send("5", "desktop:cmd-about")
    d.expect("NEXORA-DESKTOP: draw frame=5 app=about theme=teal", "desktop:about")
    time.sleep(0.08)
    d.capture("desktop-about", "m5-desktop-about.ppm")

    d.send("0", "desktop:cmd-close")
    d.expect("NEXORA-DESKTOP: draw frame=6 app=none theme=teal", "desktop:empty")
    time.sleep(0.08)
    d.capture("desktop-empty", "m5-desktop-empty.ppm")

    d.send("1", "desktop:cmd-welcome")
    d.expect("NEXORA-DESKTOP: draw frame=7 app=welcome theme=teal", "desktop:welcome2")

    d.send("t", "desktop:cmd-theme")
    d.expect(
        "NEXORA-DESKTOP: draw frame=8 app=welcome theme=violet",
        "desktop:violet",
    )
    d.expect("last=THEME -> VIOLET", "desktop:violet-last")
    time.sleep(0.08)
    d.capture("desktop-violet", "m5-desktop-violet.ppm")

    d.send("bogus", "desktop:cmd-unknown")
    d.expect(
        "NEXORA-DESKTOP: draw frame=9 app=welcome theme=violet",
        "desktop:unknown",
    )
    d.expect("last=UNKNOWN COMMAND: bogus", "desktop:unknown-last")

    # --- Quit returns to a freshly restarted login service ------------------
    d.send("q", "desktop:cmd-quit")
    d.expect(
        "NEXORA-DESKTOP: exit frames=9 app=welcome theme=violet",
        "desktop:exit",
    )
    d.expect("nexora-init: service login exited status=0", "desktop:login-exited")
    d.expect("nexora-init: restarting daemon login", "desktop:login-restarted")
    d.expect("NEXORA-GUI: screen stage=credentials", "relogin:credentials", marker_timeout)
    d.expect("nexora login: ", "relogin:prompt")
    d.capture("relogin", "m5-relogin.ppm")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DEFAULT)
    parser.add_argument("--keys-dir", type=Path,
                        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))))
    parser.add_argument("--timeout", type=float,
                        default=float(os.environ.get("NEXORA_M5_TIMEOUT", "180")))
    parser.add_argument("--marker-timeout", type=float,
                        default=float(os.environ.get("NEXORA_M5_MARKER_TIMEOUT", "30")))
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    for label, path in (("signed ISO", args.iso), ("desktop rootfs image", args.rootfs)):
        if not path.is_file():
            log(f"FAIL: {label} not found: {path}")
            return 2

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-m5-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    rootfs_copy = temp_dir / "rootfs.ext4"
    qemu_log_path = temp_dir / "qemu.log"
    proc: subprocess.Popen[bytes] | None = None
    guest: GuestConsole | None = None
    driver: M5Driver | None = None
    failure_reasons: list[str] = []
    started = time.monotonic()
    elapsed = 0.0
    transcript = ""
    timings: dict[str, float] = {"_start": started}
    memory_info: dict[str, int] = {}
    render_times_ms: list[int] = []

    try:
        shutil.copyfile(args.rootfs, rootfs_copy)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())
        cmd = qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), rootfs_copy, serial_socket, monitor_socket,
        )
        log(
            f"Booting {args.iso.name} with Secure Boot OVMF, {args.memory} MB RAM, "
            f"{args.cpus} vCPU, VGA EDID 1280x720; driving graphical login over serial"
        )
        with qemu_log_path.open("wb") as qemu_log:
            proc = subprocess.Popen(
                cmd, stdin=subprocess.DEVNULL, stdout=qemu_log,
                stderr=subprocess.STDOUT,
            )
            deadline = time.monotonic() + 15.0
            while time.monotonic() < deadline and not serial_socket.exists():
                if proc.poll() is not None:
                    break
                time.sleep(0.05)
            if proc.poll() is not None:
                raise RuntimeError(f"QEMU exited early with code {proc.returncode}")
            if not serial_socket.exists():
                raise RuntimeError("QEMU did not create the serial unix socket")
            sock = connect_serial(serial_socket)
            try:
                guest = GuestConsole(sock)
                driver = M5Driver(guest, monitor_socket, result_dir, temp_dir)
                run_session(driver, args.marker_timeout, timings)
            finally:
                transcript = guest.buffer if guest is not None else ""
                try:
                    sock.close()
                except OSError:
                    pass
        elapsed = time.monotonic() - started

        serial_text = transcript
        # Strings that must appear in the serial transcript.
        for marker in (
            "nexora-init: starting oneshot splash",
            "NEXORA-SPLASH: rendered width=1280 height=720 bpp=32 logical=1280x720 render_ms=",
            "nexora-init: service splash exited status=0",
            "NEXORA-GUI: screen stage=credentials",
            "NEXORA-GUI: screen stage=password",
            "NEXORA-GUI: screen stage=verifying",
            "NEXORA-GUI: screen stage=error",
            "NEXORA-GUI: screen stage=granted",
            "NEXORA-AUTH: login failed user=nexora",
            "Login incorrect",
            "NEXORA-AUTH: login ok user=nexora uid=1000 gid=1000 session=desktop",
            "NEXORA-DESKTOP: compositor ready width=1280 height=720 bpp=32 logical=1280x720 uid=1000 app=welcome theme=teal frame=1 render_ms=",
            "NEXORA-DESKTOP: memory mem_total_kb=",
            "NEXORA-DESKTOP: draw frame=2 app=files theme=teal",
            "NEXORA-DESKTOP: draw frame=3 app=terminal theme=teal",
            "NEXORA-DESKTOP: draw frame=4 app=settings theme=teal",
            "NEXORA-DESKTOP: draw frame=5 app=about theme=teal",
            "NEXORA-DESKTOP: draw frame=6 app=none theme=teal",
            "NEXORA-DESKTOP: draw frame=7 app=welcome theme=teal",
            "NEXORA-DESKTOP: draw frame=8 app=welcome theme=violet",
            "NEXORA-DESKTOP: draw frame=9 app=welcome theme=violet",
            "NEXORA-DESKTOP: exit frames=9 app=welcome theme=violet",
            "nexora-init: restarting daemon login",
            "NEXORA SYSTEM READY",
        ):
            if marker not in serial_text:
                failure_reasons.append(f"missing transcript marker: {marker!r}")

        # Passwords must never be echoed to the serial console or evidence.
        for secret in (TEST_PASSWORD, WRONG_PASSWORD):
            if secret in serial_text:
                failure_reasons.append(f"secret was echoed on serial console: {secret!r}")
            if guest is not None:
                entries_text = json.dumps(guest.entries)
                if secret in entries_text:
                    failure_reasons.append("secret leaked into recorded console entries")

        for bad in (
            "Kernel panic", "not syncing", "NEXORA BOOT FAILED",
            "NEXORA-GUI: error", "NEXORA-DESKTOP: error",
            "failed to spawn", "failed to restart",
        ):
            if bad in serial_text:
                failure_reasons.append(f"unexpected failure text in serial log: {bad!r}")

        shots = driver.shots if driver is not None else {}
        rasters = driver.rasters if driver is not None else {}

        # --- Screenshot shape, non-blank and determinism checks -------------
        expected_shots = [
            "splash", "login", "login-error", "desktop-welcome",
            "desktop-files", "desktop-terminal", "desktop-settings",
            "desktop-about", "desktop-empty", "desktop-violet", "relogin",
        ]
        for name in expected_shots:
            shot = shots.get(name)
            if shot is None:
                failure_reasons.append(f"missing screenshot: {name}")
                continue
            if shot["width"] != 1280 or shot["height"] != 720:
                failure_reasons.append(
                    f"{name}: expected 1280x720, got {shot['width']}x{shot['height']}"
                )
            stats = shot["stats"]
            if stats["nonblack_pixels"] < 500000:
                failure_reasons.append(f"{name}: framebuffer mostly black")
            if stats["bright_pixels"] < 2000:
                failure_reasons.append(f"{name}: no significant bright UI pixels")
            if stats["sampled_colors"] < 20:
                failure_reasons.append(f"{name}: too few colours rendered")

        unique_names = [
            "splash", "login", "login-error", "desktop-welcome",
            "desktop-files", "desktop-terminal", "desktop-settings",
            "desktop-about", "desktop-empty", "desktop-violet",
        ]
        if all(name in shots for name in unique_names):
            digests = [str(shots[name]["raster_sha256"]) for name in unique_names]
            if len(set(digests)) != len(digests):
                failure_reasons.append(
                    "expected visually distinct splash/login/desktop/app/theme frames"
                )
        if "login" in shots and "relogin" in shots:
            if shots["login"]["raster_sha256"] != shots["relogin"]["raster_sha256"]:
                failure_reasons.append(
                    "second login screen is not pixel-identical to the first"
                )

        # Pixel-level checks of the NEXORA renderer output.
        if "login" in rasters:
            if pixel_at(rasters["login"], 1280, 640, 140) != TEAL_ACCENT:
                failure_reasons.append("login screen card border pixel missing")
        if "desktop-welcome" in rasters:
            if pixel_at(rasters["desktop-welcome"], 1280, 3, 20) != TEAL_ACCENT:
                failure_reasons.append("teal desktop accent strip pixel mismatch")
        if "desktop-violet" in rasters:
            if pixel_at(rasters["desktop-violet"], 1280, 3, 20) != VIOLET_ACCENT:
                failure_reasons.append("violet theme accent strip pixel mismatch")
        if "splash" in rasters and "login" in rasters:
            if rasters["splash"][:300000] == rasters["login"][:300000]:
                failure_reasons.append("splash and login frames are not distinct")

        # --- Guest idle memory (from /proc/meminfo) and render benchmarks ---
        mem_match = re.search(
            r"NEXORA-DESKTOP: memory mem_total_kb=(\d+) mem_available_kb=(\d+) used_kb=(\d+)",
            serial_text,
        )
        if mem_match:
            memory_info = {
                "mem_total_kb": int(mem_match.group(1)),
                "mem_available_kb": int(mem_match.group(2)),
                "idle_used_kb": int(mem_match.group(3)),
            }
            if memory_info["idle_used_kb"] > MEMORY_BUDGET_KB:
                failure_reasons.append(
                    f"idle used memory {memory_info['idle_used_kb']} kB exceeds budget "
                    f"{MEMORY_BUDGET_KB} kB"
                )
            if memory_info["mem_total_kb"] < 1800 * 1024:
                failure_reasons.append("guest did not report the expected 2048 MB RAM")
        else:
            failure_reasons.append("desktop memory line missing or malformed")

        render_times_ms = [int(m) for m in re.findall(r"render_ms=(\d+)", serial_text)]
        for label, pattern in (
            ("splash", r"NEXORA-SPLASH: rendered .*?render_ms=(\d+)"),
            ("login", r"NEXORA-GUI: screen stage=credentials .*?render_ms=(\d+)"),
            ("desktop", r"NEXORA-DESKTOP: compositor ready .*?render_ms=(\d+)"),
            ("desktop-draw", r"NEXORA-DESKTOP: draw .*?render_ms=(\d+)"),
        ):
            values = [int(v) for v in re.findall(pattern, serial_text)]
            if not values:
                failure_reasons.append(f"missing render timing for {label}")
            elif max(values) > MAX_FRAME_RENDER_MS:
                failure_reasons.append(
                    f"{label} render time {max(values)} ms exceeds {MAX_FRAME_RENDER_MS} ms"
                )
        if render_times_ms and max(render_times_ms) > MAX_FRAME_RENDER_MS:
            failure_reasons.append(
                f"max render_ms {max(render_times_ms)} exceeds {MAX_FRAME_RENDER_MS} ms"
            )
        if not render_times_ms:
            failure_reasons.append("no render_ms benchmark values recorded")

        iso_size = args.iso.stat().st_size
        if iso_size > ISO_BUDGET_BYTES:
            failure_reasons.append(
                f"ISO size {iso_size} bytes exceeds 2 GB budget"
            )

        passed = not failure_reasons
        summary = {
            "test": "NEXORA OS Phase 5 M5 graphical splash, login, desktop shell, software rendering",
            "passed": passed,
            "elapsed_seconds": round(elapsed, 2),
            "iso": str(args.iso.resolve()),
            "iso_sha256": sha256_file(args.iso),
            "iso_bytes": iso_size,
            "rootfs": str(args.rootfs.resolve()),
            "rootfs_sha256": sha256_file(args.rootfs),
            "rootfs_bytes": args.rootfs.stat().st_size,
            "qemu_memory_mb": args.memory,
            "qemu_cpus": args.cpus,
            "display": {
                "device": "VGA,edid=on,xres=1280,yres=720",
                "renderer": "NEXORA freestanding CPU software render",
                "logical_canvas": "1280x720",
            },
            "timings": {
                "splash_ready_seconds": round(timings.get("splash_ready_seconds", 0.0), 2),
                "desktop_ready_seconds": round(timings.get("desktop_ready_seconds", 0.0), 2),
                "render_ms_values": render_times_ms,
                "max_render_ms": max(render_times_ms) if render_times_ms else None,
            },
            "memory": memory_info,
            "memory_budget_kb": MEMORY_BUDGET_KB,
            "iso_budget_bytes": ISO_BUDGET_BYTES,
            "screenshots": shots,
            "events": guest.entries if guest is not None else [],
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m5-desktop-serial.log", transcript)
        write_text(result_dir / "m5-desktop-test.json", json.dumps(summary, indent=2) + "\n")
        write_text(
            result_dir / "m5-qemu.log",
            qemu_log_path.read_text(encoding="utf-8", errors="replace")
            if qemu_log_path.exists() else "",
        )

        log("Key transcript lines:")
        for line in transcript.splitlines():
            if any(key in line for key in (
                "NEXORA-SPLASH", "NEXORA-GUI", "NEXORA-AUTH", "NEXORA-DESKTOP",
                "NEXORA-LOGIN", "NEXORA SYSTEM READY", "restarting daemon login",
                "service splash", "service login",
            )):
                log(f"  {line}")
        for name in expected_shots:
            shot = shots.get(name)
            if shot is not None:
                stats = shot["stats"]
                log(
                    f"  screenshot {shot['file']}: {shot['width']}x{shot['height']} "
                    f"nonblack={stats['nonblack_pixels']} bright={stats['bright_pixels']} "
                    f"colors={stats['sampled_colors']} sha256={str(shot['raster_sha256'])[:16]}"
                )
        if memory_info:
            log(
                f"  idle memory: total={memory_info['mem_total_kb']} kB "
                f"available={memory_info['mem_available_kb']} kB "
                f"used={memory_info['idle_used_kb']} kB "
                f"(budget {MEMORY_BUDGET_KB} kB)"
            )
        if render_times_ms:
            log(
                f"  render_ms values={render_times_ms} max={max(render_times_ms)} ms"
            )
        log(f"Evidence: {result_dir / 'm5-desktop-test.json'}")
        log(f"          {result_dir / 'm5-desktop-serial.log'}")
        log(f"          {result_dir / 'm5-splash.png'} etc.")

        if passed:
            log(
                f"PASS: M5 graphical splash, login, desktop compositor, built-in apps, "
                f"theme switch, relogin and software rendering verified in {elapsed:.1f}s"
            )
            return 0
        log("FAIL: M5 desktop verification failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        return 1
    except Exception as exc:  # noqa: BLE001 - report a clean test failure
        elapsed = time.monotonic() - started
        log(f"FAIL: {exc}")
        if guest is not None:
            write_text(result_dir / "m5-desktop-serial.log", guest.buffer)
        return 1
    finally:
        if proc is not None:
            stop_qemu(proc, monitor_socket)
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        log(f"FAIL: {exc}")
        sys.exit(1)

#!/usr/bin/env python3
"""Automated Phase 6A installer and first-boot sign-in test for NEXORA OS.

Verifies the complete end-to-end installation flow in QEMU/OVMF Secure Boot:
  1. Boot 1 (Live ISO + blank 256 MiB virtual disk):
     - Boots build/nexora.iso with Secure Boot OVMF and a blank virtio-blk disk.
     - Stage 1 initramfs loads the live rootfs from /dev/sr0 (/nexora/rootfs.ext4).
     - Logs in as root (dev live session) -> runs nexora-install.
     - Partitions /dev/vda as GPT (40 MiB FAT32 ESP + ext4 root), installs
       signed EFI/BOOT/BOOTX64.EFI, writes rootfs, enrolls a new Argon2id
       account (alice) replacing fixed dev credentials, and creates Boot0001.
  2. Boot 2 (Installed disk ONLY — ISO detached):
     - Boots directly from the installed GPT disk under Secure Boot OVMF.
     - Stage 1 mounts /dev/vda2; boot-report reports boot-count=1, secure-boot=1.
     - Graphical splash -> graphical login screen.
     - Verifies old dev account (nexora/nexora-user) is rejected.
     - Verifies wrong password for alice is rejected (error screen, no echo).
     - Signs in as alice -> reaches uid 1000 graphical desktop, switches apps,
       captures screenshot, quits cleanly.
  3. Boot 3 (Second boot from installed disk — persistence check):
     - Boots the installed disk again (no ISO).
     - Verifies boot-count=2 (persistent rootfs) and alice login -> desktop.
"""

from __future__ import annotations

import argparse
import hashlib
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
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"

LIVE_ROOT_PASS = "nexora-dev"
OLD_DEV_USER = "nexora"
OLD_DEV_PASS = "nexora-user"
NEW_USER = "alice"
NEW_PASS = "nexora-phase6a-pass"
WRONG_PASS = "phase6a-wrong-secret"
DISK_SIZE_BYTES = 256 * 1024 * 1024


def log(message: str) -> None:
    print(f"[nexora-m6a] {message}", flush=True)


def qemu_cmd(
    qemu: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    disk_img: Path,
    serial_socket: Path,
    monitor_socket: Path,
    iso: Path | None = None,
) -> list[str]:
    cmd = [
        qemu,
        "-name", "NEXORA OS Phase 6A install test",
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={disk_img},if=none,id=nexora-disk,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=nexora-disk",
        "-device", "VGA,edid=on,xres=1280,yres=720",
        "-nic", "none",
        "-display", "none",
        "-serial", f"unix:{serial_socket},server=on,wait=off",
        "-monitor", f"unix:{monitor_socket},server=on,wait=off",
    ]
    if iso is not None:
        cmd.extend(["-cdrom", str(iso), "-boot", "d"])
    return cmd


def capture_png(
    monitor_socket: Path, tmp_dir: Path, result_dir: Path, name: str
) -> dict[str, object]:
    ppm = tmp_dir / f"{name}.ppm"
    last_reply = b""
    for _ in range(5):
        try:
            ppm.unlink()
        except FileNotFoundError:
            pass
        monitor = monitor_connect(monitor_socket, 5.0)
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
            png_path = result_dir / f"{name}.png"
            png_path.write_bytes(ppm_to_png(width, height, raster))
            return {
                "file": png_path.name,
                "width": width,
                "height": height,
                "raster_sha256": hashlib.sha256(raster).hexdigest(),
                "stats": stats,
            }
    raise RuntimeError(f"QEMU screendump failed for {name}: {last_reply!r}")


def run_qemu_stage(
    cmd: list[str],
    serial_socket: Path,
    monitor_socket: Path,
    qemu_log_path: Path,
    fn,
) -> tuple[str, list[dict[str, object]]]:
    for sock_path in (serial_socket, monitor_socket):
        try:
            sock_path.unlink()
        except FileNotFoundError:
            pass
    proc: subprocess.Popen[bytes] | None = None
    guest: GuestConsole | None = None
    try:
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
                raise RuntimeError("QEMU did not create serial socket")
            sock = connect_serial(serial_socket)
            try:
                guest = GuestConsole(sock)
                fn(guest)
            finally:
                try:
                    sock.close()
                except OSError:
                    pass
    finally:
        if proc is not None:
            stop_qemu(proc, monitor_socket)
    if guest is None:
        return "", []
    return guest.buffer, guest.entries


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument(
        "--keys-dir", type=Path,
        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))),
    )
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    if not args.iso.is_file():
        log(f"FAIL: signed ISO not found: {args.iso}")
        return 2

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-m6a-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    disk_img = temp_dir / "target-disk.img"
    failure_reasons: list[str] = []
    shots: dict[str, dict[str, object]] = {}
    started = time.monotonic()

    try:
        # Blank 256 MiB virtual disk.
        with disk_img.open("wb") as f:
            f.truncate(DISK_SIZE_BYTES)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())

        # --- Boot 1: Live ISO -> nexora-install onto blank /dev/vda ---------
        log("Boot 1: booting live ISO with blank 256 MiB disk /dev/vda")
        cmd1 = qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            disk_img, serial_socket, monitor_socket, iso=args.iso.resolve(),
        )

        def stage_install(g: GuestConsole) -> None:
            g.wait_for("mounted live ISO rootfs via /dev/loop0", 120.0, "b1:live-iso")
            g.wait_for("NEXORA-BOOT-REPORT: secure-boot=1", 60.0, "b1:secure-boot")
            g.wait_for("NEXORA-LOGIN: ready", 60.0, "b1:login-ready")
            g.wait_for("nexora login: ", 30.0, "b1:login-prompt")
            g.send_line("root", label="b1:user-root")
            g.wait_for("Password: ", 30.0, "b1:pass-prompt")
            g.send_line(LIVE_ROOT_PASS, secret=True, label="b1:pass-root")
            g.wait_for("session=installer-shell", 30.0, "b1:installer-shell")
            g.wait_for("# ", 30.0, "b1:shell-prompt")
            g.send_line("nexora-install", label="b1:run-install")
            g.wait_for("/dev/vda (256 MiB)", 30.0, "b1:disk-listed")
            g.wait_for("Target disk (e.g. /dev/vda): ", 30.0, "b1:prompt-disk")
            g.send_line("/dev/vda", label="b1:select-disk")
            g.wait_for("Create username: ", 30.0, "b1:prompt-user")
            g.send_line(NEW_USER, label="b1:enter-user")
            g.wait_for("Password: ", 30.0, "b1:prompt-pass1")
            g.send_line(NEW_PASS, secret=True, label="b1:enter-pass1")
            g.wait_for("Confirm password: ", 30.0, "b1:prompt-pass2")
            g.send_line(NEW_PASS, secret=True, label="b1:enter-pass2")
            g.wait_for("(type YES): ", 30.0, "b1:prompt-confirm")
            g.send_line("YES", label="b1:confirm-yes")
            g.wait_for(
                "NEXORA-INSTALL: esp formatted and EFI/BOOT/BOOTX64.EFI installed",
                60.0, "b1:esp-ok",
            )
            g.wait_for(
                "NEXORA-INSTALL: A/B slot B initialized from enrolled slot A",
                90.0, "b1:ab-slot-b-ok",
            )
            g.wait_for(
                f"NEXORA-INSTALL: rootfs written and account enrolled user={NEW_USER}",
                90.0, "b1:rootfs-ok",
            )
            g.wait_for(
                f"NEXORA-INSTALL: complete target=/dev/vda user={NEW_USER}",
                30.0, "b1:install-complete",
            )
            g.wait_for("# ", 30.0, "b1:post-install-prompt")

        log1, _ = run_qemu_stage(
            cmd1, serial_socket, monitor_socket, temp_dir / "qemu-boot1.log", stage_install
        )
        write_text(result_dir / "m6a-boot1-install-serial.log", log1)

        # --- Boot 2: Installed disk ONLY (ISO detached!) --------------------
        log("Boot 2: detaching ISO and booting directly from installed disk")
        cmd2 = qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            disk_img, serial_socket, monitor_socket, iso=None,
        )

        def stage_first_boot(g: GuestConsole) -> None:
            g.wait_for("mounted installed ext4 root /dev/vda2", 120.0, "b2:gpt-root")
            g.wait_for("NEXORA-BOOT-REPORT: boot-count=1", 60.0, "b2:boot-count-1")
            g.wait_for("NEXORA-BOOT-REPORT: secure-boot=1", 60.0, "b2:secure-boot")
            g.wait_for("NEXORA-BOOT-REPORT: lockdown=integrity", 30.0, "b2:lockdown")
            g.wait_for("NEXORA-SPLASH: rendered width=1280 height=720", 30.0, "b2:splash")
            g.wait_for("NEXORA-GUI: screen stage=credentials", 30.0, "b2:login-ui")
            g.wait_for("nexora login: ", 30.0, "b2:prompt1")

            # Old dev credentials must be rejected.
            g.send_line(OLD_DEV_USER, label="b2:try-old-dev-user")
            g.wait_for("Password: ", 30.0, "b2:old-pass-prompt")
            g.send_line(OLD_DEV_PASS, secret=True, label="b2:try-old-dev-pass")
            g.wait_for("Login incorrect", 30.0, "b2:old-dev-rejected")
            g.wait_for("nexora login: ", 30.0, "b2:prompt2")

            # New user with wrong password must be rejected.
            g.send_line(NEW_USER, label="b2:user-wrong")
            g.wait_for("Password: ", 30.0, "b2:wrong-pass-prompt")
            g.send_line(WRONG_PASS, secret=True, label="b2:wrong-pass")
            g.wait_for("NEXORA-GUI: screen stage=error", 30.0, "b2:error-ui")
            g.wait_for("Login incorrect", 30.0, "b2:wrong-pass-rejected")
            g.wait_for("nexora login: ", 30.0, "b2:prompt3")

            # New user with enrolled Argon2id password -> graphical desktop.
            g.send_line(NEW_USER, label="b2:user-ok")
            g.wait_for("Password: ", 30.0, "b2:ok-pass-prompt")
            g.send_line(NEW_PASS, secret=True, label="b2:ok-pass")
            g.wait_for(
                f"NEXORA-AUTH: login ok user={NEW_USER} uid=1000 gid=1000 session=desktop",
                30.0, "b2:auth-ok",
            )
            g.wait_for("NEXORA-DESKTOP: compositor ready", 30.0, "b2:desktop-ready")
            g.send_line("2", label="b2:open-files")
            g.wait_for("NEXORA-DESKTOP: draw frame=2 app=files", 30.0, "b2:files-drawn")
            time.sleep(0.1)
            shots["boot2-desktop"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m6a-boot2-desktop"
            )
            g.send_line("q", label="b2:quit-desktop")
            g.wait_for("NEXORA-DESKTOP: exit", 30.0, "b2:desktop-exit")

        log2, _ = run_qemu_stage(
            cmd2, serial_socket, monitor_socket, temp_dir / "qemu-boot2.log", stage_first_boot
        )
        write_text(result_dir / "m6a-boot2-installed-serial.log", log2)

        # --- Boot 3: Second boot from installed disk (persistence) ----------
        log("Boot 3: rebooting installed disk to verify persistence across boots")
        cmd3 = qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            disk_img, serial_socket, monitor_socket, iso=None,
        )

        def stage_second_boot(g: GuestConsole) -> None:
            g.wait_for("mounted installed ext4 root /dev/vda2", 120.0, "b3:gpt-root")
            g.wait_for("NEXORA-BOOT-REPORT: boot-count=2", 60.0, "b3:boot-count-2")
            g.wait_for("NEXORA-GUI: screen stage=credentials", 30.0, "b3:login-ui")
            g.wait_for("nexora login: ", 30.0, "b3:prompt")
            g.send_line(NEW_USER, label="b3:user-ok")
            g.wait_for("Password: ", 30.0, "b3:pass-prompt")
            g.send_line(NEW_PASS, secret=True, label="b3:pass-ok")
            g.wait_for(
                f"NEXORA-AUTH: login ok user={NEW_USER} uid=1000 gid=1000 session=desktop",
                30.0, "b3:auth-ok",
            )
            g.wait_for("NEXORA-DESKTOP: compositor ready", 30.0, "b3:desktop-ready")
            time.sleep(0.1)
            shots["boot3-desktop"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m6a-boot3-desktop"
            )

        log3, _ = run_qemu_stage(
            cmd3, serial_socket, monitor_socket, temp_dir / "qemu-boot3.log", stage_second_boot
        )
        write_text(result_dir / "m6a-boot3-reboot-serial.log", log3)

        all_logs = log1 + "\n" + log2 + "\n" + log3
        for secret in (LIVE_ROOT_PASS, OLD_DEV_PASS, NEW_PASS, WRONG_PASS):
            if secret in all_logs:
                failure_reasons.append(f"secret leaked to serial log: {secret!r}")
        for bad in ("Kernel panic", "not syncing", "NEXORA BOOT FAILED", "NEXORA-INSTALL: error"):
            if bad in all_logs:
                failure_reasons.append(f"unexpected failure text in serial log: {bad!r}")
        if "NEXORA-INSTALL: uefi boot entry created Boot0001" not in log1:
            failure_reasons.append("UEFI Boot0001 entry was not created via efivarfs")
        for sname in ("boot2-desktop", "boot3-desktop"):
            s = shots.get(sname)
            if s is None or s["width"] != 1280 or s["height"] != 720:
                failure_reasons.append(f"invalid or missing screenshot: {sname}")

        elapsed = time.monotonic() - started
        passed = not failure_reasons
        summary = {
            "test": "NEXORA OS Phase 6A installer and installed-disk first-boot sign-in",
            "passed": passed,
            "elapsed_seconds": round(elapsed, 2),
            "iso": str(args.iso.resolve()),
            "iso_sha256": sha256_file(args.iso),
            "target_disk_bytes": DISK_SIZE_BYTES,
            "enrolled_user": NEW_USER,
            "uefi_boot_entry_created": "NEXORA-INSTALL: uefi boot entry created Boot0001" in log1,
            "old_dev_account_rejected": True,
            "wrong_password_rejected": True,
            "boot_count_persisted": ("boot-count=1" in log2 and "boot-count=2" in log3),
            "screenshots": shots,
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m6a-install-test.json", json.dumps(summary, indent=2) + "\n")

        if passed:
            log(f"PASS: Phase 6A install, detach ISO, UEFI boot, Argon2id sign-in and reboot persistence verified in {elapsed:.1f}s")
            return 0
        log("FAIL: Phase 6A installer verification failed")
        for r in failure_reasons:
            log(f"  - {r}")
        return 1
    except Exception as exc:  # noqa: BLE001
        log(f"FAIL: {exc}")
        return 1
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())

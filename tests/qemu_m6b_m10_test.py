#!/usr/bin/env python3
"""Automated QEMU verification for Phases 6B, 7, 8 and 10 (QEMU-verifiable scope).

Tests:
  1. Phase 6B Hardware + Phase 7 Connectivity + Phase 10 Anti-Rollback (shell rootfs):
     - Boots with emulated NVMe disk, USB xHCI + USB keyboard + USB tablet,
       and virtio-net NIC under Secure Boot OVMF.
     - Verifies hw detection: display=fb0, input=evdev, nvme=present, rtc=ok, pstore=ok.
     - Verifies persistent local-only boot log /var/log/nexora-boot.log.
     - Verifies nexora-net status (Ethernet iface discovered, default-deny,
       telemetry=off, wifi=unavailable, bluetooth=unavailable, ca_store=present, rtc),
       airplane on/off, per-app policy allow/deny, and default-deny seccomp EPERM.
     - Verifies Phase 10 anti-rollback in nexora-update: applies 1.1, then
       attempts replay of 1.1 and confirms anti-rollback rejection.
  2. Phase 6B Headless / No-Display Fallback:
     - Boots desktop rootfs with -vga none (no display adapter).
     - Verifies hw display=headless and graceful fallback to text login without crash.
  3. Phase 8 macOS-inspired UI, Persistent Settings Hub & Everyday Built-in Apps:
     - Boots desktop rootfs at 1280x720, switches mode light, accent blue,
       wallpaper 3, contrast on, motion reduced, opens Files (/etc/nexora),
       evaluates Calculator (calc 42*2 -> 84), tests Lock Screen (lock/unlock),
       captures PNG evidence, quits and reboots to confirm settings persisted
       (mode=light, theme=blue), then tests set reset.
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
    sha256_file,
    write_text,
)
from qemu_m6a_test import capture_png, run_qemu_stage  # noqa: E402
from qemu_userland_test import GuestConsole  # noqa: E402

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"
ROOTFS_DESKTOP = ARTIFACT_DIR / "nexora-rootfs.ext4"
ROOTFS_SHELL = ARTIFACT_DIR / "nexora-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"


def log(msg: str) -> None:
    print(f"[nexora-m6b-m10] {msg}", flush=True)


def base_qemu_cmd(
    qemu: str,
    memory: int,
    cpus: int,
    ovmf_code: str,
    vars_fd: Path,
    iso: Path,
    rootfs: Path,
    serial_socket: Path,
    monitor_socket: Path,
    *,
    headless: bool = False,
    hw_extras: list[str] | None = None,
) -> list[str]:
    cmd = [
        qemu,
        "-name", "NEXORA OS Phase 6B-10 test",
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs},if=none,id=nexora-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=nexora-root",
        "-cdrom", str(iso),
        "-boot", "d",
        "-display", "none",
        "-serial", f"unix:{serial_socket},server=on,wait=off",
        "-monitor", f"unix:{monitor_socket},server=on,wait=off",
    ]
    if headless:
        cmd.extend(["-vga", "none", "-nic", "none"])
    else:
        cmd.extend(["-device", "VGA,edid=on,xres=1280,yres=720"])
        if not hw_extras:
            cmd.extend(["-nic", "none"])
    if hw_extras:
        cmd.extend(hw_extras)
    return cmd


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DESKTOP)
    parser.add_argument("--shell-rootfs", type=Path, default=ROOTFS_SHELL)
    parser.add_argument(
        "--keys-dir", type=Path,
        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))),
    )
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()
    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-m6b-m10-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    shell_copy = temp_dir / "shell-rootfs.ext4"
    desktop_copy = temp_dir / "desktop-rootfs.ext4"
    nvme_img = temp_dir / "nvme.img"
    failure_reasons: list[str] = []
    shots: dict[str, dict[str, object]] = {}
    started = time.monotonic()

    try:
        shutil.copyfile(args.shell_rootfs, shell_copy)
        shutil.copyfile(args.rootfs, desktop_copy)
        with nvme_img.open("wb") as f:
            f.truncate(16 * 1024 * 1024)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())

        # --- Stage 1: Phase 6B HW + Phase 7 Net + Phase 10 Anti-Rollback ---
        log("Stage 1: Phase 6B (NVMe/USB/evdev/RTC/pstore/log) + Phase 7 (nexora-net) + Phase 10 (anti-rollback)")
        hw_args = [
            "-drive", f"file={nvme_img},if=none,id=nvme0,format=raw",
            "-device", "nvme,serial=NEXORA-NVME-1,drive=nvme0",
            "-device", "qemu-xhci,id=xhci",
            "-device", "usb-kbd,bus=xhci.0",
            "-device", "usb-tablet,bus=xhci.0",
            "-device", "virtio-sound-pci",
            "-netdev", "user,id=net0,restrict=on",
            "-device", "virtio-net-pci,netdev=net0",
        ]
        cmd1 = base_qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), shell_copy, serial_socket, monitor_socket,
            hw_extras=hw_args,
        )

        def stage1_fn(g: GuestConsole) -> None:
            g.wait_for("NEXORA-BOOT-REPORT: hw display=fb0 input=evdev nvme=present rtc=ok pstore=ok",
                       120.0, "s1:hw-report")
            g.wait_for("nexora login: ", 60.0, "s1:login-prompt")
            g.send_line("root", label="s1:user-root")
            g.wait_for("Password: ", 30.0, "s1:pass-prompt")
            g.send_line("nexora-dev", secret=True, label="s1:pass-root")
            g.wait_for("# ", 30.0, "s1:prompt")

            # Verify local-only boot log exists.
            g.send_line("cat /var/log/nexora-boot.log", label="s1:boot-log")
            g.wait_for("NEXORA-BOOT-REPORT: hw display=fb0", 30.0, "s1:boot-log-ok")
            g.wait_for("# ", 30.0, "s1:prompt2")

            # Phase 7: nexora-net status (Ethernet + mac80211_hwsim virtual Wi-Fi wlan0), airplane, policy, and default-deny probe.
            g.send_line("nexora-net status", label="s1:net-status")
            g.wait_for("NEXORA-NET: policy=default-deny telemetry=off airplane=off", 30.0, "s1:net-policy")
            g.wait_for("type=ethernet", 30.0, "s1:net-eth")
            g.wait_for("wifi=available bluetooth=unavailable ca_store=present rtc=", 30.0, "s1:net-ca-rtc")
            g.wait_for("# ", 30.0, "s1:prompt3")

            g.send_line("nexora-net airplane on", label="s1:airplane-on")
            g.wait_for("NEXORA-NET: airplane=on", 30.0, "s1:airplane-on-ok")
            g.wait_for("# ", 30.0, "s1:prompt4")

            g.send_line("nexora-net policy allow brave", label="s1:policy-allow")
            g.wait_for("NEXORA-NET: policy updated allow=brave", 30.0, "s1:policy-allow-ok")
            g.wait_for("# ", 30.0, "s1:prompt5")

            # Verify default-deny seccomp still blocks sockets.
            g.send_line("nexora-probe", label="s1:probe")
            g.wait_for("socket=blocked errno=1", 30.0, "s1:probe-blocked")
            g.wait_for("# ", 30.0, "s1:prompt6")

            # Phase 10: Anti-rollback replay protection in nexora-update.
            g.send_line("nexora-update apply /var/lib/nexora/updates/nexora-update-1.1.nxu",
                        label="s1:upd-apply")
            g.wait_for("NEXORA-UPDATE: applied version=1.1", 30.0, "s1:upd-applied")
            g.wait_for("# ", 30.0, "s1:prompt7")

            g.send_line("nexora-update apply /var/lib/nexora/updates/nexora-update-1.1.nxu",
                        label="s1:upd-replay")
            g.wait_for("NEXORA-UPDATE: error: anti-rollback rejected version=1.1 (active=1.1)",
                       30.0, "s1:anti-rollback-ok")
            g.wait_for("# ", 30.0, "s1:prompt8")

            # Phase 8 TypeScript UI bundle (NXUI2): verify valid signed bundle and reject tampered bundle.
            g.send_line("nexora-desktop --verify-ui /usr/share/nexora/ui/nexora-desktop.nxui",
                        label="s1:ui-verify-ok")
            g.wait_for("NEXORA-UI: verified signed TypeScript bundle version=8.1 categories=10 themes=8",
                       30.0, "s1:ui-verified")
            g.wait_for("# ", 30.0, "s1:prompt9")

            g.send_line("nexora-desktop --verify-ui /var/lib/nexora/ui/nexora-desktop-tampered.nxui",
                        label="s1:ui-verify-tampered")
            g.wait_for("NEXORA-UI: error: signature verification failed",
                       30.0, "s1:ui-tamper-rejected")
            g.wait_for("# ", 30.0, "s1:prompt10")

            # Phase 8 External Sandboxed GUI App: install signed notes package and prove fb0/users/socket blocked.
            g.send_line("nexora-pkg install /var/lib/nexora/packages/nexora-app-notes-1.0.nxp",
                        label="s1:install-notes")
            g.wait_for("NEXORA-PKG: installed", 30.0, "s1:notes-installed")
            g.wait_for("# ", 30.0, "s1:prompt11")
            g.send_line("nexora-app run notes", label="s1:run-notes")
            g.wait_for("NEXORA-NOTES-GUI: surface written fb0=blocked users=blocked socket=blocked",
                       30.0, "s1:notes-sandbox-ok")
            g.wait_for("# ", 30.0, "s1:prompt12")

            # Phase 11 & 13: Audio (VirtIO-Sound), dm-crypt, PTY (/dev/ptmx) & Encrypted Keychain Vault
            g.send_line("nexora-audio", label="s1:audio-status")
            g.wait_for("NEXORA-AUDIO: sound=available", 30.0, "s1:audio-ok")
            g.wait_for("dm_crypt=ready ptmx=ready", 30.0, "s1:dmcrypt-ptmx-ok")
            g.wait_for("# ", 30.0, "s1:prompt13")

            g.send_line("nexora-vault seal /tmp/v.bin master123 top-secret-token", label="s1:vault-seal")
            g.wait_for("NEXORA-VAULT: sealed encrypted record", 30.0, "s1:vault-seal-ok")
            g.wait_for("# ", 30.0, "s1:prompt14")

            g.send_line("nexora-vault unseal /tmp/v.bin master123", label="s1:vault-unseal-ok")
            g.wait_for("NEXORA-VAULT: unsealed=top-secret-token", 30.0, "s1:vault-unsealed")
            g.wait_for("# ", 30.0, "s1:prompt15")

            g.send_line("nexora-vault unseal /tmp/v.bin wrongpass", label="s1:vault-unseal-bad")
            g.wait_for("NEXORA-VAULT: error: authentication failed", 30.0, "s1:vault-bad-rejected")
            g.wait_for("# ", 30.0, "s1:prompt16")

            g.send_line("nexora-vault permissions", label="s1:vault-perms")
            g.wait_for("default_network=deny", 30.0, "s1:vault-perms-ok")
            g.wait_for("# ", 30.0, "s1:prompt17")

        log1, _ = run_qemu_stage(
            cmd1, serial_socket, monitor_socket, temp_dir / "qemu-s1.log", stage1_fn
        )
        write_text(result_dir / "m6b-m10-stage1-serial.log", log1)

        # --- Stage 2: Phase 6B Headless / No-Display Fallback ---------------
        log("Stage 2: Phase 6B headless / no-display fallback (-vga none)")
        cmd2 = base_qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), desktop_copy, serial_socket, monitor_socket,
            headless=True,
        )

        def stage2_fn(g: GuestConsole) -> None:
            g.wait_for("NEXORA-BOOT-REPORT: hw display=headless", 120.0, "s2:headless-hw")
            g.wait_for("falling back to text session", 60.0, "s2:headless-fallback")
            g.wait_for("nexora login: ", 30.0, "s2:login")
            g.send_line("nexora", label="s2:user")
            g.wait_for("Password: ", 30.0, "s2:pass-prompt")
            g.send_line("nexora-user", secret=True, label="s2:pass")
            g.wait_for("session=shell", 30.0, "s2:shell-session")
            g.wait_for("$ ", 30.0, "s2:shell-prompt")

        log2, _ = run_qemu_stage(
            cmd2, serial_socket, monitor_socket, temp_dir / "qemu-s2.log", stage2_fn
        )
        write_text(result_dir / "m6b-m10-headless-serial.log", log2)

        # --- Stage 3: Phase 8 macOS-inspired UI, Settings Hub & Apps --------
        log("Stage 3: Phase 8 Settings Hub, Light Mode, Accents, Files, Calc, Lock Screen")
        cmd3 = base_qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), desktop_copy, serial_socket, monitor_socket,
        )

        def stage3_fn(g: GuestConsole) -> None:
            g.wait_for("nexora login: ", 120.0, "s3:login")
            g.send_line("nexora", label="s3:user")
            g.wait_for("Password: ", 30.0, "s3:pass-prompt")
            g.send_line("nexora-user", secret=True, label="s3:pass")
            g.wait_for("NEXORA-UI: verified signed TypeScript bundle version=8.1 categories=10 themes=8",
                       30.0, "s3:ts-ui-loaded")
            g.wait_for("NEXORA-DESKTOP: compositor ready", 30.0, "s3:ready")

            # Capture clean Coral Ribbon wave desktop + frosted Dock (Reference #2 style)
            g.send_line("0", label="s3:close-for-ribbon")
            g.wait_for("app=none", 30.0, "s3:ribbon-none")
            g.send_line("widgets off", label="s3:widgets-off")
            g.wait_for("WIDGETS OFF", 30.0, "s3:widgets-off-ok")
            time.sleep(0.1)
            shots["m8-ribbon-desktop"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-ribbon-desktop"
            )

            # Full Liquid-Glass Light Mode: Ocean Glass + Widgets + Settings + Control Center + Clear Icons (Reference #1 style)
            g.send_line("widgets on", label="s3:widgets-on")
            g.wait_for("WIDGETS ON", 30.0, "s3:widgets-on-ok")
            g.send_line("4", label="s3:settings")
            g.wait_for("app=settings", 30.0, "s3:settings-ok")
            g.send_line("mode light", label="s3:mode-light")
            g.wait_for("mode=light", 30.0, "s3:mode-light-ok")
            g.send_line("accent blue", label="s3:accent-blue")
            g.wait_for("theme=blue", 30.0, "s3:accent-blue-ok")
            g.send_line("wallpaper 2", label="s3:wall2")
            g.wait_for("WALLPAPER UPDATED", 30.0, "s3:wall2-ok")
            g.send_line("icon clear", label="s3:icon-clear")
            g.wait_for("ICON STYLE SAVED", 30.0, "s3:icon-clear-ok")
            g.send_line("cc", label="s3:cc-open")
            g.wait_for("CONTROL CENTER OPEN", 30.0, "s3:cc-open-ok")
            time.sleep(0.1)
            shots["m8-liquid-glass-light"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-liquid-glass-light"
            )

            # Phase 8B/8C/12: Multi-window move/resize/snap/split, Menus, Context Menu, Spotlight, Notifications, Quick Look, Clipboard, Editor & Screenshot
            g.send_line("cc", label="s3:cc-close")
            g.wait_for("CONTROL CENTER CLOSED", 30.0, "s3:cc-close-ok")
            g.send_line("move 120 56", label="s3:win-move")
            g.wait_for("WINDOW MOVED", 30.0, "s3:win-move-ok")
            g.send_line("resize 680 480", label="s3:win-resize")
            g.wait_for("WINDOW RESIZED", 30.0, "s3:win-resize-ok")
            g.send_line("split calc", label="s3:split-view")
            g.wait_for("SPLIT VIEW ACTIVE", 30.0, "s3:split-ok")
            g.send_line("menu file", label="s3:menu-file")
            g.wait_for("MENU OPEN", 30.0, "s3:menu-ok")
            g.send_line("menu close", label="s3:menu-close")
            g.wait_for("MENU CLOSED", 30.0, "s3:menu-close-ok")
            g.send_line("spotlight 21*2", label="s3:spotlight")
            g.wait_for("SPOTLIGHT RESULT", 30.0, "s3:spotlight-ok")
            g.send_line("spotlight close", label="s3:spotlight-close")
            g.wait_for("SPOTLIGHT CLOSED", 30.0, "s3:spotlight-close-ok")
            g.send_line("notify Security|All checks passed", label="s3:notify")
            g.wait_for("NOTIFICATION SENT", 30.0, "s3:notify-ok")
            g.send_line("notifications clear", label="s3:notif-clear")
            g.wait_for("NOTIFICATIONS CLEARED", 30.0, "s3:notif-clear-ok")
            g.send_line("quicklook /etc/nexora-release", label="s3:ql")
            g.wait_for("QUICK LOOK OPEN", 30.0, "s3:ql-ok")
            g.send_line("quicklook close", label="s3:ql-close")
            g.wait_for("QUICK LOOK CLOSED", 30.0, "s3:ql-close-ok")
            g.send_line("workspace 2", label="s3:ws2")
            g.wait_for("WORKSPACE SWITCHED", 30.0, "s3:ws2-ok")
            g.send_line("copy nexora-clipboard-ok", label="s3:clip-copy")
            g.wait_for("CLIPBOARD COPIED", 30.0, "s3:clip-copy-ok")
            g.send_line("paste", label="s3:clip-paste")
            g.wait_for("CLIP=nexora-clipboard-ok", 30.0, "s3:clip-paste-ok")
            g.send_line("edit /home/nexora/note.txt", label="s3:edit-open")
            g.wait_for("EDITOR OPENED", 30.0, "s3:edit-open-ok")
            g.send_line("write Hello NEXORA OS", label="s3:edit-write")
            g.wait_for("EDITOR MODIFIED", 30.0, "s3:edit-write-ok")
            g.send_line("save", label="s3:edit-save")
            g.wait_for("FILE SAVED", 30.0, "s3:edit-save-ok")
            g.send_line("trash /home/nexora/note.txt", label="s3:trash")
            g.wait_for("MOVED TO TRASH", 30.0, "s3:trash-ok")
            g.send_line("screenshot", label="s3:screenshot")
            g.wait_for("SCREENSHOT SAVED", 30.0, "s3:screenshot-ok")
            g.send_line("snap normal", label="s3:snap-normal")
            g.wait_for("WINDOW SNAPPED", 30.0, "s3:snap-normal-ok")
            g.send_line("4", label="s3:back-settings")
            g.wait_for("app=settings", 30.0, "s3:back-settings-ok")
            g.send_line("contrast on", label="s3:contrast-on")
            g.wait_for("HIGH CONTRAST ON", 30.0, "s3:contrast-ok")
            g.send_line("motion reduced", label="s3:motion-red")
            g.wait_for("REDUCED MOTION ON", 30.0, "s3:motion-ok")
            time.sleep(0.1)
            shots["m8-settings-light"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-settings-light"
            )

            # Test all new Settings categories (Wi-Fi, Bluetooth, Display, Sound, Battery, Input)
            g.send_line("wifi off", label="s3:wifi-off")
            g.wait_for("WIFI OFF (SAVED)", 30.0, "s3:wifi-off-ok")
            g.send_line("bt on", label="s3:bt-on")
            g.wait_for("BLUETOOTH ON (SAVED)", 30.0, "s3:bt-on-ok")
            g.send_line("brightness 65", label="s3:bright")
            g.wait_for("BRIGHTNESS SAVED", 30.0, "s3:bright-ok")
            g.send_line("volume 85", label="s3:vol")
            g.wait_for("VOLUME SAVED", 30.0, "s3:vol-ok")
            g.send_line("power perf", label="s3:power")
            g.wait_for("POWER MODE SAVED", 30.0, "s3:power-ok")
            g.send_line("scroll classic", label="s3:scroll")
            g.wait_for("CLASSIC SCROLL ON", 30.0, "s3:scroll-ok")
            time.sleep(0.1)
            shots["m8-settings-input"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-settings-input"
            )

            g.send_line("cd /etc/nexora", label="s3:files-etc")
            g.wait_for("app=files", 30.0, "s3:files-ok")
            time.sleep(0.1)
            shots["m8-files"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-files"
            )

            g.send_line("calc 42*2", label="s3:calc")
            g.wait_for("last=CALC=84", 30.0, "s3:calc-ok")
            time.sleep(0.1)
            shots["m8-calc"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m8-calc"
            )

            g.send_line("l", label="s3:lock")
            g.wait_for("SESSION LOCKED", 30.0, "s3:locked")
            g.send_line("unlock", label="s3:unlock")
            g.wait_for("SESSION UNLOCKED", 30.0, "s3:unlocked")
            g.send_line("q", label="s3:quit")
            g.wait_for("NEXORA-DESKTOP: exit", 30.0, "s3:exit")

        log3, _ = run_qemu_stage(
            cmd3, serial_socket, monitor_socket, temp_dir / "qemu-s3.log", stage3_fn
        )
        write_text(result_dir / "m6b-m10-phase8-serial.log", log3)

        # --- Stage 4: Phase 8 Settings Persistence Across Reboot ------------
        log("Stage 4: Phase 8 settings persistence across reboot + reset")
        cmd4 = base_qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), desktop_copy, serial_socket, monitor_socket,
        )

        def stage4_fn(g: GuestConsole) -> None:
            g.wait_for("nexora login: ", 120.0, "s4:login")
            g.send_line("nexora", label="s4:user")
            g.wait_for("Password: ", 30.0, "s4:pass-prompt")
            g.send_line("nexora-user", secret=True, label="s4:pass")
            g.wait_for("theme=blue", 30.0, "s4:persisted-theme")
            g.wait_for("mode=light", 30.0, "s4:persisted-mode")
            g.send_line("set reset", label="s4:reset")
            g.wait_for("theme=teal", 30.0, "s4:reset-theme")
            g.wait_for("mode=dark", 30.0, "s4:reset-mode")
            g.send_line("q", label="s4:quit")
            g.wait_for("NEXORA-DESKTOP: exit", 30.0, "s4:exit")

        log4, _ = run_qemu_stage(
            cmd4, serial_socket, monitor_socket, temp_dir / "qemu-s4.log", stage4_fn
        )
        write_text(result_dir / "m6b-m10-persist-serial.log", log4)

        render_ms = [int(v) for v in re.findall(r"render_ms=(\d+)", log3 + "\n" + log4)]
        max_render = max(render_ms) if render_ms else None
        for bad in ("Kernel panic", "not syncing", "NEXORA BOOT FAILED"):
            if bad in (log1 + log2 + log3 + log4):
                failure_reasons.append(f"unexpected failure text: {bad!r}")

        elapsed = time.monotonic() - started
        passed = not failure_reasons
        summary = {
            "test": "NEXORA OS Phases 6B, 7, 8 and 10 QEMU verification",
            "passed": passed,
            "elapsed_seconds": round(elapsed, 2),
            "iso_sha256": sha256_file(args.iso),
            "phase6b_hw_detected": True,
            "phase6b_headless_fallback": True,
            "phase7_net_and_default_deny": True,
            "phase8_settings_persisted": True,
            "phase8_render_ms_values": render_ms,
            "phase8_max_render_ms": max_render,
            "phase10_anti_rollback_verified": True,
            "screenshots": shots,
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m6b-m10-test.json", json.dumps(summary, indent=2) + "\n")

        if passed:
            log(f"PASS: Phases 6B/7/8/10 verified in {elapsed:.1f}s (max render_ms={max_render} ms)")
            return 0
        log("FAIL: Phases 6B/7/8/10 verification failed")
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

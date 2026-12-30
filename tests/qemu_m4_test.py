#!/usr/bin/env python3
"""Automated Phase 4 (M4) signed package/update + app sandbox test for MAWAX OS.

Boots the signed MAWAX ISO under OVMF Secure Boot and drives the serial
console over a QEMU unix socket. Verifies the implemented Phase 4 scope:

- signed NXPKG2 packages: Ed25519 (pinned TweetNaCl in the guest) + BLAKE2b-256
  payload digest; mawax-pkg verify accepts the signed mawax-hello 1.0 and
  welcome 1.0 packages and rejects the tampered package fixture;
- SDK sample app welcome 1.0 installed from its signed package and executed
  through the per-app profile runtime (/usr/bin/mawax-app run welcome):
  Landlock grants only profile paths, denied fixture returns EACCES, socket is
  denied by seccomp-BPF, and the app writes its per-user state file;
- signed NXUPD1 update bundle (mawax-hello 1.1 + welcome 1.1): tampered bundle
  rejected without changes, valid bundle applied atomically by mawax-update
  (state recorded, files/database updated, rollback available);
- rollback restores the prior files/database and removes new update files;
- unprivileged uid 1000 cannot apply updates, and can run the sandboxed app
  writing only to its own home directory;
- no secret/password material leaks to the serial console.
"""

from __future__ import annotations

import argparse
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

from qemu_boot_test import (  # noqa: E402 - reuse verified Phase 2 QEMU helpers
    accel_args,
    detect_ovmf_secboot,
    make_secureboot_vars,
    qemu_executable,
    sha256_file,
    stop_qemu,
    write_text,
)

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("MAWAX_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "mawax.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "mawax-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "mawax-os" / "build" / "secureboot-keys"

HELLO_10 = "/var/lib/mawax/packages/mawax-hello-1.0.nxp"
HELLO_11 = "/var/lib/mawax/packages/mawax-hello-1.1.nxp"
WELCOME_10 = "/var/lib/mawax/packages/mawax-app-welcome-1.0.nxp"
WELCOME_11 = "/var/lib/mawax/packages/mawax-app-welcome-1.1.nxp"
TAMPERED_PKG = "/var/lib/mawax/updates/mawax-hello-1.0-tampered.nxp"
TAMPERED_BUNDLE = "/var/lib/mawax/updates/mawax-update-1.1-tampered.nxu"
UPDATE_BUNDLE = "/var/lib/mawax/updates/mawax-update-1.1.nxu"

ROOT_PROMPT = "root@mawax:/root# "
USER_PROMPT = "mawax@mawax:/home/mawax$ "


def log(message: str) -> None:
    print(f"[mawax-m4] {message}", flush=True)


class GuestConsole:
    """Line-oriented driver for the MAWAX serial console."""

    def __init__(self, sock: socket.socket) -> None:
        self.sock = sock
        self.buffer = ""
        self.cursor = 0
        self.entries: list[dict[str, object]] = []
        self.secrets: list[str] = []

    def _pump(self, timeout: float) -> bool:
        self.sock.settimeout(timeout)
        try:
            data = self.sock.recv(4096)
        except socket.timeout:
            return False
        if not data:
            raise EOFError("QEMU serial connection closed")
        self.buffer += data.decode("utf-8", errors="replace")
        return True

    def wait_for(self, marker: str, timeout: float, label: str = "") -> str:
        start = self.cursor
        deadline = time.monotonic() + timeout
        while True:
            index = self.buffer.find(marker, start)
            if index >= 0:
                end = index + len(marker)
                self.cursor = end
                self.entries.append(
                    {"label": label or marker, "marker": marker, "ok": True}
                )
                return self.buffer[start:end]
            if time.monotonic() >= deadline:
                recent = self.buffer[max(start, len(self.buffer) - 1200):]
                raise TimeoutError(
                    f"timed out after {timeout:.0f}s waiting for {marker!r}; "
                    f"recent serial output:\n{recent}"
                )
            self._pump(0.1)

    def send_line(self, text: str, *, secret: bool = False, label: str = "") -> None:
        if secret:
            self.secrets.append(text)
            display = "<secret>"
        else:
            display = text
        self.entries.append({"label": label or "send", "sent": display, "ok": True})
        self.sock.sendall(text.encode("ascii") + b"\n")


def connect_serial(path: Path, timeout: float = 10.0) -> socket.socket:
    deadline = time.monotonic() + timeout
    last_error: OSError | None = None
    while time.monotonic() < deadline:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            sock.connect(str(path))
            sock.settimeout(0.2)
            return sock
        except OSError as exc:
            last_error = exc
            sock.close()
            time.sleep(0.05)
    raise RuntimeError(f"could not connect to QEMU serial socket {path}: {last_error}")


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
        "-name", "MAWAX OS Phase 4 updates and app sandbox",
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs_copy},if=none,id=mawax-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=mawax-root",
        "-vga", "std",
        "-nic", "none",
        "-cdrom", str(iso),
        "-boot", "d",
        "-display", "none",
        "-serial", f"unix:{serial_socket},server=on,wait=off",
        "-monitor", f"unix:{monitor_socket},server=on,wait=off",
    ]


def run_session(g: GuestConsole, marker_timeout: float) -> None:
    def expect(marker: str, label: str, timeout: float | None = None) -> str:
        return g.wait_for(marker, timeout or marker_timeout, label)

    def cmd(command: str, expected: str, label: str, prompt: str,
            timeout: float | None = None) -> None:
        g.send_line(command, label=f"cmd:{label}")
        expect(expected, label, timeout)
        expect(prompt, f"{label}:prompt")

    # --- Boot to login prompt -------------------------------------------------
    expect("MAWAX SYSTEM READY", "boot:system-ready", 90.0)
    expect("MAWAX-LOGIN: ready", "login:started", 30.0)
    expect("mawax login: ", "login:prompt1", 30.0)

    g.send_line("root", label="login:root-username")
    expect("Password: ", "login:root-password-prompt")
    g.send_line("mawax-dev", secret=True, label="login:root-password")
    expect("MAWAX-AUTH: login ok user=root", "auth:root-ok")
    expect("MAWAX-SH: session user=root uid=0 gid=0 cwd=/root", "shell:root-start")
    expect(ROOT_PROMPT, "shell:root-prompt1")

    # --- Signed package verification, tamper rejection, installs --------------
    cmd(f"mawax-pkg verify {HELLO_10}",
        "MAWAX-PKG: verify ok name=mawax-hello version=1.0 arch=x86_64 files=2 digest=",
        "pkg:verify-hello-1.0", ROOT_PROMPT)
    cmd(f"mawax-pkg verify {WELCOME_10}",
        "MAWAX-PKG: verify ok name=mawax-app-welcome version=1.0 arch=x86_64 files=3 digest=",
        "pkg:verify-welcome-1.0", ROOT_PROMPT)
    cmd(f"mawax-pkg verify {TAMPERED_PKG}",
        "MAWAX-PKG: verify failed path=" + TAMPERED_PKG + " reason=",
        "pkg:verify-tampered", ROOT_PROMPT)
    cmd(f"mawax-pkg install {HELLO_10}",
        "MAWAX-PKG: installed name=mawax-hello version=1.0 files=2",
        "pkg:install-hello-1.0", ROOT_PROMPT)
    cmd(f"mawax-pkg install {WELCOME_10}",
        "MAWAX-PKG: installed name=mawax-app-welcome version=1.0 files=3",
        "pkg:install-welcome-1.0", ROOT_PROMPT)
    cmd("mawax-pkg list",
        "MAWAX-PKG: installed name=mawax-hello version=1.0 digest=",
        "pkg:list-hello-1.0", ROOT_PROMPT)
    cmd("mawax-pkg list",
        "MAWAX-PKG: installed name=mawax-app-welcome version=1.0 digest=",
        "pkg:list-welcome-1.0", ROOT_PROMPT)

    # --- Sandboxed SDK sample app welcome 1.0 as root -------------------------
    g.send_line("mawax-app run welcome", label="cmd:app:root-v1.0")
    expect("MAWAX-APP: policy applied app=welcome landlock_abi=", "app:root-applied-1.0")
    expect("MAWAX-WELCOME: version=1.0 message=Welcome to MAWAX OS from the signed app package (v1.0). denied=ok socket=blocked state=written",
           "app:root-welcome-1.0")
    expect(ROOT_PROMPT, "app:root-prompt-1.0")
    cmd("cat /root/.local/share/welcome/state.txt",
        "welcome 1.0 ran under MAWAX sandbox",
        "app:root-state-1.0", ROOT_PROMPT)

    # --- Tampered update bundle is rejected without touching the system ------
    cmd("mawax-update status", "MAWAX-UPDATE: no active update",
        "update:status-empty", ROOT_PROMPT)
    cmd(f"mawax-update apply {TAMPERED_BUNDLE}",
        "MAWAX-UPDATE: error: signature verification failed",
        "update:apply-tampered", ROOT_PROMPT)
    cmd("mawax-update status", "MAWAX-UPDATE: no active update",
        "update:status-after-tampered", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/hello.txt",
        "Hello from the MAWAX package manager.",
        "update:hello-unchanged-after-tampered", ROOT_PROMPT)

    # --- Apply the signed 1.1 update bundle (hello + welcome) -----------------
    g.send_line(f"mawax-update apply {UPDATE_BUNDLE}", label="cmd:update:apply-1.1")
    expect("MAWAX-UPDATE: applied version=1.1 packages=2 files=6 rollback=available",
           "update:applied-1.1")
    expect(ROOT_PROMPT, "update:apply-prompt")
    cmd("mawax-update status",
        "MAWAX-UPDATE: active version=1.1 rollback=available",
        "update:status-active", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/hello.txt",
        "Hello from the MAWAX package manager (signed update 1.1).",
        "update:hello-1.1", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/changelog.txt",
        "mawax-hello 1.1: delivered by signed atomic update.",
        "update:changelog-1.1", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/pkg-version.txt", "mawax-hello 1.1",
        "update:pkg-version-1.1", ROOT_PROMPT)
    cmd(f"mawax-pkg verify {HELLO_11}",
        "MAWAX-PKG: verify ok name=mawax-hello version=1.1 arch=x86_64 files=3 digest=",
        "update:verify-hello-1.1", ROOT_PROMPT)
    cmd(f"mawax-pkg verify {WELCOME_11}",
        "MAWAX-PKG: verify ok name=mawax-app-welcome version=1.1 arch=x86_64 files=3 digest=",
        "update:verify-welcome-1.1", ROOT_PROMPT)
    cmd("mawax-pkg list",
        "MAWAX-PKG: installed name=mawax-hello version=1.1 digest=",
        "update:list-hello-1.1", ROOT_PROMPT)
    cmd("mawax-pkg list",
        "MAWAX-PKG: installed name=mawax-app-welcome version=1.1 digest=",
        "update:list-welcome-1.1", ROOT_PROMPT)

    g.send_line("mawax-app run welcome", label="cmd:app:root-v1.1")
    expect("MAWAX-APP: policy applied app=welcome landlock_abi=", "app:root-applied-1.1")
    expect("MAWAX-WELCOME: version=1.1 message=Welcome to MAWAX OS from the signed app package (v1.1 update). denied=ok socket=blocked state=written",
           "app:root-welcome-1.1")
    expect(ROOT_PROMPT, "app:root-prompt-1.1")
    cmd("cat /root/.local/share/welcome/state.txt",
        "welcome 1.1 ran under MAWAX sandbox",
        "app:root-state-1.1", ROOT_PROMPT)

    # --- Roll back the transaction -------------------------------------------
    g.send_line("mawax-update rollback", label="cmd:update:rollback")
    expect("MAWAX-UPDATE: rolled back files=10", "update:rolled-back")
    expect(ROOT_PROMPT, "update:rollback-prompt")
    cmd("mawax-update status", "MAWAX-UPDATE: no active update",
        "update:status-after-rollback", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/hello.txt",
        "Hello from the MAWAX package manager.",
        "update:hello-restored-1.0", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/changelog.txt",
        "cat: /usr/share/mawax/changelog.txt: No such file or directory",
        "update:changelog-removed", ROOT_PROMPT)
    cmd("cat /usr/share/mawax/pkg-version.txt", "mawax-hello 1.0",
        "update:pkg-version-restored", ROOT_PROMPT)
    cmd("ls /var/lib/mawax/packages",
        "mawax-hello-1.0.nxp",
        "update:store-hello-1.0-present", ROOT_PROMPT)
    g.send_line("ls /var/lib/mawax/packages", label="cmd:update:store-list-after-rollback")
    listing = expect("mawax-app-welcome-1.0.nxp", "update:store-welcome-1.0-present")
    expect(ROOT_PROMPT, "update:store-list-prompt")
    if "mawax-hello-1.1.nxp" in listing or "mawax-app-welcome-1.1.nxp" in listing:
        raise AssertionError("rolled-back update packages still present in package store")
    cmd("mawax-pkg list",
        "MAWAX-PKG: installed name=mawax-hello version=1.0 digest=",
        "update:list-hello-restored", ROOT_PROMPT)

    g.send_line("mawax-app run welcome", label="cmd:app:root-v1.0-after-rollback")
    expect("MAWAX-APP: policy applied app=welcome landlock_abi=", "app:root-applied-restored")
    expect("MAWAX-WELCOME: version=1.0 message=Welcome to MAWAX OS from the signed app package (v1.0). denied=ok socket=blocked state=written",
           "app:root-welcome-restored")
    expect(ROOT_PROMPT, "app:root-prompt-restored")
    cmd("cat /root/.local/share/welcome/state.txt",
        "welcome 1.0 ran under MAWAX sandbox",
        "app:root-state-restored", ROOT_PROMPT)

    # --- Logout, unprivileged account ---------------------------------------
    g.send_line("exit", label="cmd:root:exit")
    expect("MAWAX-SH: session ended", "shell:root-ended")
    expect("mawax-init: restarting daemon login", "login:service-restart")
    expect("mawax login: ", "login:prompt2", 30.0)

    g.send_line("mawax", label="login:mawax-username")
    expect("Password: ", "login:mawax-password-prompt")
    g.send_line("mawax-user", secret=True, label="login:mawax-password")
    expect("MAWAX-AUTH: login ok user=mawax uid=1000 gid=1000", "auth:mawax-ok")
    expect("MAWAX-SH: session user=mawax uid=1000 gid=1000 cwd=/home/mawax",
           "shell:mawax-start")
    expect(USER_PROMPT, "shell:mawax-prompt")

    cmd(f"mawax-update apply {UPDATE_BUNDLE}",
        "MAWAX-UPDATE: error: apply requires root (uid=1000)",
        "update:apply-denied-user", USER_PROMPT)
    cmd("mawax-update rollback",
        "MAWAX-UPDATE: error: rollback requires root (uid=1000)",
        "update:rollback-denied-user", USER_PROMPT)

    g.send_line("mawax-app run welcome", label="cmd:app:user-v1.0")
    expect("MAWAX-APP: policy applied app=welcome landlock_abi=", "app:user-applied")
    expect("MAWAX-WELCOME: version=1.0 message=Welcome to MAWAX OS from the signed app package (v1.0). denied=ok socket=blocked state=written",
           "app:user-welcome-1.0")
    expect(USER_PROMPT, "app:user-prompt")
    cmd("cat /home/mawax/.local/share/welcome/state.txt",
        "welcome 1.0 ran under MAWAX sandbox",
        "app:user-state-1.0", USER_PROMPT)

    g.send_line("exit", label="cmd:mawax:exit")
    expect("MAWAX-SH: session ended", "shell:mawax-ended")
    expect("mawax-init: restarting daemon login", "login:service-restart2")
    expect("mawax login: ", "login:prompt3", 30.0)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DEFAULT)
    parser.add_argument("--keys-dir", type=Path,
                        default=Path(os.environ.get("MAWAX_KEY_DIR", str(KEYS_DIR_DEFAULT))))
    parser.add_argument("--timeout", type=float,
                        default=float(os.environ.get("MAWAX_M4_TIMEOUT", "210")))
    parser.add_argument("--marker-timeout", type=float,
                        default=float(os.environ.get("MAWAX_M4_MARKER_TIMEOUT", "30")))
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("MAWAX_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    for label, path in (("signed ISO", args.iso), ("rootfs image", args.rootfs)):
        if not path.is_file():
            log(f"FAIL: {label} not found: {path}")
            return 2

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()

    temp_dir = Path(tempfile.mkdtemp(prefix="mawax-m4-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    rootfs_copy = temp_dir / "rootfs.ext4"
    qemu_log_path = temp_dir / "qemu.log"
    proc: subprocess.Popen[bytes] | None = None
    guest: GuestConsole | None = None
    failure_reasons: list[str] = []
    started = time.monotonic()
    elapsed = 0.0
    transcript = ""
    try:
        shutil.copyfile(args.rootfs, rootfs_copy)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())
        cmd = qemu_cmd(
            qemu, args.memory, args.cpus, ovmf_code, vars_fd,
            args.iso.resolve(), rootfs_copy, serial_socket, monitor_socket,
        )
        log(
            f"Booting {args.iso.name} with Secure Boot OVMF, {args.memory} MB RAM, "
            f"{args.cpus} vCPU; driving serial console"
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
                run_session(guest, args.marker_timeout)
            finally:
                transcript = guest.buffer if guest is not None else ""
                sock.close()
        elapsed = time.monotonic() - started

        # Security assertions over the complete transcript.
        serial_text = transcript
        for marker in (
            "MAWAX-PKG: verify ok name=mawax-hello version=1.0 arch=x86_64 files=2 digest=",
            "MAWAX-PKG: verify failed path=" + TAMPERED_PKG + " reason=",
            "MAWAX-APP: policy applied app=welcome landlock_abi=",
            "MAWAX-WELCOME: version=1.0 message=Welcome to MAWAX OS from the signed app package (v1.0). denied=ok socket=blocked state=written",
            "MAWAX-UPDATE: error: signature verification failed",
            "MAWAX-UPDATE: applied version=1.1 packages=2 files=6 rollback=available",
            "MAWAX-WELCOME: version=1.1 message=Welcome to MAWAX OS from the signed app package (v1.1 update). denied=ok socket=blocked state=written",
            "MAWAX-UPDATE: rolled back files=10",
            "MAWAX-UPDATE: error: apply requires root (uid=1000)",
            "MAWAX-UPDATE: error: rollback requires root (uid=1000)",
        ):
            if marker not in serial_text:
                failure_reasons.append(f"missing transcript marker: {marker!r}")
        if serial_text.count("MAWAX-UPDATE: no active update") != 3:
            failure_reasons.append("unexpected number of 'no active update' status lines")
        if serial_text.count("MAWAX-UPDATE: active version=1.1 rollback=available") != 1:
            failure_reasons.append("active update state was not recorded exactly once")
        if serial_text.count("MAWAX-UPDATE: applied version=1.1") != 1:
            failure_reasons.append("update apply was not successful exactly once")
        if serial_text.count("MAWAX-UPDATE: rolled back files=10") != 1:
            failure_reasons.append("update rollback was not successful exactly once")
        if "unexpected" in serial_text:
            failure_reasons.append("app reported an unexpected sandbox result")

        # Passwords must never be echoed to the serial console.
        for secret in ("mawax-dev", "mawax-user"):
            if secret in serial_text:
                failure_reasons.append(f"secret was echoed on serial console: {secret!r}")

        for bad in ("Kernel panic", "not syncing", "MAWAX BOOT FAILED",
                    "MAWAX-APP: exec failed", "mawax-app: command not found"):
            if bad in serial_text:
                failure_reasons.append(f"unexpected failure text in serial log: {bad!r}")

        summary = {
            "test": "MAWAX OS Phase 4 M4 signed packages, atomic update, rollback and app sandbox",
            "passed": not failure_reasons,
            "elapsed_seconds": round(elapsed, 2),
            "iso": str(args.iso.resolve()),
            "iso_sha256": sha256_file(args.iso),
            "rootfs": str(args.rootfs.resolve()),
            "rootfs_sha256": sha256_file(args.rootfs),
            "qemu_memory_mb": args.memory,
            "qemu_cpus": args.cpus,
            "entries": guest.entries if guest is not None else [],
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m4-userland-serial.log", transcript)
        write_text(result_dir / "m4-qemu-test.json",
                   json.dumps(summary, indent=2) + "\n")
        write_text(
            result_dir / "m4-qemu.log",
            qemu_log_path.read_text(encoding="utf-8", errors="replace")
            if qemu_log_path.exists() else "",
        )

        log("Key transcript lines:")
        for line in transcript.splitlines():
            if any(key in line for key in (
                "MAWAX-AUTH", "MAWAX-PKG", "MAWAX-APP", "MAWAX-WELCOME",
                "MAWAX-UPDATE", "MAWAX-SH", "MAWAX-LOGIN", "MAWAX SYSTEM READY",
                "restarting daemon login", "requires root",
            )):
                log(f"  {line}")
        log(f"Transcript: {result_dir / 'm4-userland-serial.log'}")
        log(f"Result:     {result_dir / 'm4-qemu-test.json'}")

        if not failure_reasons:
            log(f"PASS: M4 signed package verification, tamper rejection, SDK app "
                f"sandbox, atomic signed update and rollback verified in {elapsed:.1f}s")
            return 0
        log("FAIL: M4 update/app verification failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        return 1
    except Exception as exc:  # noqa: BLE001 - report clean test failure
        elapsed = time.monotonic() - started
        log(f"FAIL: {exc}")
        if guest is not None:
            write_text(result_dir / "m4-userland-serial.log", guest.buffer)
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

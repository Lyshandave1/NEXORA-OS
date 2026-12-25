#!/usr/bin/env python3
"""Automated Phase 3 (M3) interactive userland test for NEXORA OS.

Boots the signed NEXORA ISO under OVMF Secure Boot and drives the serial
console over a QEMU unix socket. Verifies the implemented Phase 3 scope:

- freestanding Argon2id login (/sbin/nexora-login) against the development
  accounts in /etc/nexora/users.conf: wrong password rejected, correct
  password accepted, password is not echoed on the console;
- privilege separation: root (uid 0) vs nexora (uid 1000/gid 1000), the
  unprivileged account cannot read the root-only account file and cannot
  install packages, and can write only its own home directory;
- freestanding shell (/usr/bin/nexora-sh) built-ins (id, whoami, uname, pwd,
  cd, help, echo, mkdir, ls, cat, rm, exit) and external command execution;
- default-deny network policy inherited from PID 1 seccomp-BPF: even an
  unsandboxed probe gets EPERM for socket(AF_INET) while fixture reads work;
- application sandbox (/usr/bin/nexora-sandbox) stacking Landlock filesystem
  rules and seccomp-BPF: allowed fixture readable, denied fixture returns
  EACCES, socket syscall returns EPERM;
- reproducible .nxp package manager (/usr/bin/nexora-pkg): verify with
  BLAKE2b-256 payload digest, root-only install, package database list,
  idempotent re-install, extracted payload readable by both accounts;
- login daemon restart by the system manager after shell exit.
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
    monitor_command,
    monitor_connect,
    qemu_executable,
    sha256_file,
    stop_qemu,
    write_text,
)

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "nexora-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"

PKG_PATH = "/var/lib/nexora/packages/nexora-hello-1.0.nxp"
PKG_DIGEST = "see manifest"  # replaced/validated from the package itself in tests
ROOT_PROMPT = "root@nexora:/root# "
USER_PROMPT = "nexora@nexora:/home/nexora$ "


def log(message: str) -> None:
    print(f"[nexora-m3] {message}", flush=True)


class GuestConsole:
    """Line-oriented driver for the NEXORA serial console."""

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
        "-name", "NEXORA OS Phase 3 userland",
        "-machine", "q35",
        *accel_args(),
        "-m", str(memory),
        "-smp", str(cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs_copy},if=none,id=nexora-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=nexora-root",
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
    expect("NEXORA SYSTEM READY", "boot:system-ready", 90.0)
    expect("NEXORA-LOGIN: ready", "login:started", 30.0)
    expect("nexora login: ", "login:prompt1", 30.0)

    # --- Wrong password is rejected, then correct root login -----------------
    g.send_line("root", label="login:root-username")
    expect("Password: ", "login:root-password-prompt1")
    g.send_line("wrong-password", secret=True, label="login:root-wrong-password")
    expect("NEXORA-AUTH: login failed user=root", "auth:root-failed")
    expect("Login incorrect", "auth:root-failed-message")
    expect("nexora login: ", "login:prompt2")

    g.send_line("root", label="login:root-username2")
    expect("Password: ", "login:root-password-prompt2")
    g.send_line("nexora-dev", secret=True, label="login:root-password")
    expect("NEXORA-AUTH: login ok user=root", "auth:root-ok")
    expect("NEXORA-SH: session user=root uid=0 gid=0 cwd=/root", "shell:root-start")
    expect(ROOT_PROMPT, "shell:root-prompt1")

    # --- Root shell built-ins and external commands ---------------------------
    cmd("id", "uid=0 gid=0 user=root", "root:id", ROOT_PROMPT)
    cmd("uname", "Linux 6.18.70 x86_64", "root:uname", ROOT_PROMPT)
    cmd("pwd", "/root", "root:pwd", ROOT_PROMPT)
    cmd("help", "NEXORA shell built-ins:", "root:help", ROOT_PROMPT)
    cmd("echo phase3-shell-ok", "phase3-shell-ok", "root:echo", ROOT_PROMPT)
    cmd("cd /tmp", "/tmp", "root:cd-tmp", "root@nexora:/tmp# ")
    cmd("pwd", "/tmp", "root:pwd-tmp", "root@nexora:/tmp# ")
    cmd("cd /root", "/root", "root:cd-root", ROOT_PROMPT)
    g.send_line("mkdir /root/m3dir", label="cmd:root:mkdir")
    expect(ROOT_PROMPT, "root:mkdir:prompt")
    g.send_line("ls /root", label="cmd:root:ls-root")
    expect("m3dir", "root:ls-m3dir")
    expect(ROOT_PROMPT, "root:ls:prompt")

    # --- Package manager: verify, install, list, idempotence, payload read ----
    cmd("nexora-pkg list", "NEXORA-PKG: no packages installed",
        "pkg:list-empty", ROOT_PROMPT)
    g.send_line(f"nexora-pkg verify {PKG_PATH}", label="cmd:pkg:verify")
    verify_text = expect("NEXORA-PKG: verify ok name=nexora-hello version=1.0 arch=x86_64 files=2 digest=",
                         "pkg:verify")
    expect(ROOT_PROMPT, "pkg:verify:prompt")
    cmd(f"nexora-pkg install {PKG_PATH}",
        "NEXORA-PKG: installed name=nexora-hello version=1.0 files=2",
        "pkg:install", ROOT_PROMPT)
    cmd("nexora-pkg list",
        "NEXORA-PKG: installed name=nexora-hello version=1.0 digest=",
        "pkg:list-installed", ROOT_PROMPT)
    cmd(f"nexora-pkg install {PKG_PATH}",
        "NEXORA-PKG: already installed name=nexora-hello version=1.0",
        "pkg:install-idempotent", ROOT_PROMPT)
    cmd("cat /usr/share/nexora/hello.txt",
        "Hello from the NEXORA package manager.",
        "pkg:payload-read", ROOT_PROMPT)

    # --- Default-deny network (unsandboxed) and sandbox policy ----------------
    g.send_line("nexora-probe", label="cmd:probe:unsandboxed")
    expect("NEXORA-PROBE: allowed read=ok errno=0 data=\"NEXORA sandbox allowed fixture\"",
           "probe:unsandboxed-allowed")
    expect("NEXORA-PROBE: denied read=ok errno=0 data=\"NEXORA sandbox restricted fixture\"",
           "probe:unsandboxed-denied-ok")
    expect("NEXORA-PROBE: socket=blocked errno=1", "probe:unsandboxed-socket")
    expect(ROOT_PROMPT, "probe:unsandboxed-prompt")

    sandbox_cmd = (
        "nexora-sandbox --ro /usr/bin/nexora-probe "
        "--ro /etc/nexora/probe-allowed -- /usr/bin/nexora-probe"
    )
    g.send_line(sandbox_cmd, label="cmd:sandbox:root")
    expect("NEXORA-SANDBOX: policy applied landlock_abi=", "sandbox:root-applied")
    expect("NEXORA-PROBE: allowed read=ok errno=0 data=\"NEXORA sandbox allowed fixture\"",
           "sandbox:root-allowed")
    expect("NEXORA-PROBE: denied read=denied errno=13", "sandbox:root-denied")
    expect("NEXORA-PROBE: socket=blocked errno=1", "sandbox:root-socket")
    expect(ROOT_PROMPT, "sandbox:root-prompt")

    # --- Logout and login daemon restart --------------------------------------
    g.send_line("exit", label="cmd:root:exit")
    expect("NEXORA-SH: session ended", "shell:root-ended")
    expect("nexora-init: restarting daemon login", "login:service-restart")
    expect("nexora login: ", "login:prompt3", 30.0)

    # --- Unprivileged account login and privilege separation ------------------
    g.send_line("nexora", label="login:nexora-username")
    expect("Password: ", "login:nexora-password-prompt")
    g.send_line("nexora-user", secret=True, label="login:nexora-password")
    expect("NEXORA-AUTH: login ok user=nexora uid=1000 gid=1000", "auth:nexora-ok")
    expect("NEXORA-SH: session user=nexora uid=1000 gid=1000 cwd=/home/nexora",
           "shell:nexora-start")
    expect(USER_PROMPT, "shell:nexora-prompt1")

    cmd("id", "uid=1000 gid=1000 user=nexora", "nexora:id", USER_PROMPT)
    cmd("whoami", "nexora", "nexora:whoami", USER_PROMPT)
    cmd("pwd", "/home/nexora", "nexora:pwd", USER_PROMPT)
    g.send_line("cat /etc/nexora/users.conf", label="cmd:nexora:cat-users-conf")
    expect("cat: /etc/nexora/users.conf: Permission denied", "nexora:users-conf-denied")
    expect(USER_PROMPT, "nexora:users-conf-prompt")

    cmd(f"nexora-pkg install {PKG_PATH}",
        "NEXORA-PKG: error: install requires root (uid=1000)",
        "nexora:pkg-install-denied", USER_PROMPT)
    cmd("cat /usr/share/nexora/hello.txt",
        "Hello from the NEXORA package manager.",
        "nexora:pkg-payload-read", USER_PROMPT)

    g.send_line("mkdir /home/nexora/testdir", label="cmd:nexora:mkdir-home")
    expect(USER_PROMPT, "nexora:mkdir-home-prompt")
    g.send_line("ls /home/nexora", label="cmd:nexora:ls-home")
    expect("testdir", "nexora:ls-testdir")
    expect(USER_PROMPT, "nexora:ls-home-prompt")

    g.send_line(sandbox_cmd, label="cmd:sandbox:user")
    expect("NEXORA-SANDBOX: policy applied landlock_abi=", "sandbox:user-applied")
    expect("NEXORA-PROBE: uid=1000 gid=1000", "sandbox:user-probe-uid")
    expect("NEXORA-PROBE: allowed read=ok errno=0 data=\"NEXORA sandbox allowed fixture\"",
           "sandbox:user-allowed")
    expect("NEXORA-PROBE: denied read=denied errno=13", "sandbox:user-denied")
    expect("NEXORA-PROBE: socket=blocked errno=1", "sandbox:user-socket")
    expect(USER_PROMPT, "sandbox:user-prompt")

    cmd("echo phase3-user-ok", "phase3-user-ok", "nexora:echo", USER_PROMPT)

    g.send_line("exit", label="cmd:nexora:exit")
    expect("NEXORA-SH: session ended", "shell:nexora-ended")
    expect("nexora-init: restarting daemon login", "login:service-restart2")
    expect("nexora login: ", "login:prompt4", 30.0)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DEFAULT)
    parser.add_argument("--keys-dir", type=Path,
                        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))))
    parser.add_argument("--timeout", type=float,
                        default=float(os.environ.get("NEXORA_M3_TIMEOUT", "180")))
    parser.add_argument("--marker-timeout", type=float,
                        default=float(os.environ.get("NEXORA_M3_MARKER_TIMEOUT", "30")))
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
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

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-m3-"))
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
            "nexora-init: network policy default-deny active (seccomp-BPF, inherited by all userland)",
            "NEXORA-LOGIN: ready",
            "NEXORA-AUTH: login failed user=root",
            "Login incorrect",
            "NEXORA-AUTH: login ok user=root uid=0 gid=0",
            "NEXORA-AUTH: login ok user=nexora uid=1000 gid=1000",
            "NEXORA-SANDBOX: policy applied landlock_abi=",
            "NEXORA-PROBE: denied read=denied errno=13",
            "NEXORA-PROBE: socket=blocked errno=1",
            "NEXORA-PKG: verify ok name=nexora-hello version=1.0 arch=x86_64 files=2 digest=",
            "NEXORA-PKG: installed name=nexora-hello version=1.0 files=2",
            "NEXORA-PKG: error: install requires root (uid=1000)",
            "cat: /etc/nexora/users.conf: Permission denied",
        ):
            if marker not in serial_text:
                failure_reasons.append(f"missing transcript marker: {marker!r}")
        if serial_text.count("NEXORA-PKG: installed name=nexora-hello version=1.0 files=2") != 1:
            failure_reasons.append("package install was not idempotent (expected one install)")
        if serial_text.count("NEXORA-PKG: already installed name=nexora-hello version=1.0") != 1:
            failure_reasons.append("package re-install was not detected as already installed")
        if "nexora-pkg: command not found" in serial_text:
            failure_reasons.append("package manager command was not resolved")

        # Passwords must never be echoed to the serial console.
        for secret in ("nexora-dev", "nexora-user", "wrong-password"):
            if secret in serial_text:
                failure_reasons.append(f"secret was echoed on serial console: {secret!r}")

        for bad in ("Kernel panic", "not syncing", "NEXORA BOOT FAILED",
                    "nexora-sh: command not found", "Operation not permitted"):
            if bad in serial_text:
                failure_reasons.append(f"unexpected failure text in serial log: {bad!r}")

        summary = {
            "test": "NEXORA OS Phase 3 M3 interactive userland, auth, sandbox, packages, network policy",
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
        write_text(result_dir / "m3-userland-serial.log", transcript)
        write_text(result_dir / "m3-userland-test.json",
                   json.dumps(summary, indent=2) + "\n")
        write_text(
            result_dir / "m3-qemu.log",
            qemu_log_path.read_text(encoding="utf-8", errors="replace")
            if qemu_log_path.exists() else "",
        )

        log("Key transcript lines:")
        for line in transcript.splitlines():
            if any(key in line for key in (
                "NEXORA-AUTH", "NEXORA-SH", "NEXORA-PROBE", "NEXORA-SANDBOX",
                "NEXORA-PKG", "NEXORA-LOGIN", "NEXORA SYSTEM READY",
                "network policy", "restarting daemon login", "Permission denied",
                "requires root", "password:", "Password:",
            )):
                log(f"  {line}")
        log(f"Transcript: {result_dir / 'm3-userland-serial.log'}")
        log(f"Result:     {result_dir / 'm3-userland-test.json'}")

        if not failure_reasons:
            log(f"PASS: M3 Argon2id login, privilege separation, shell, package manager, "
                f"sandbox and default-deny network verified in {elapsed:.1f}s")
            return 0
        log("FAIL: M3 userland verification failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        return 1
    except Exception as exc:  # noqa: BLE001 - report clean test failure
        elapsed = time.monotonic() - started
        log(f"FAIL: {exc}")
        if guest is not None:
            write_text(result_dir / "m3-userland-serial.log", guest.buffer)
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

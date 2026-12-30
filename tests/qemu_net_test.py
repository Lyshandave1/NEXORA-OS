#!/usr/bin/env python3
"""Automated Phase 7B live DHCPv4 + Ethernet + DNS + seccomp-preservation test.

Boots the signed MAWAX/Mawax ISO under OVMF Secure Boot with QEMU user-mode
networking (-netdev user + virtio-net-pci) and verifies:
  1. PID 1 spawns isolated mawax-netd BEFORE default-deny seccomp-BPF lock
  2. mawax-netd brings up eth0, completes RFC 2131 DHCPv4 (10.0.2.15),
     configures gateway (10.0.2.2) & DNS (10.0.2.3), writes /run/mawax/net.state
  3. mawax-net status reports connected DHCP lease (ip=10.0.2.15, gw=10.0.2.2)
  4. mawax-net renew succeeds via IPC with mawax-netd
  5. Userland default-deny seccomp-BPF is STILL active: mawax-probe gets EPERM
     on socket(AF_INET)
"""

from __future__ import annotations

import http.server
import json
import os
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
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

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("MAWAX_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "mawax.iso"
ROOTFS_DEFAULT = ARTIFACT_DIR / "mawax-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "mawax-os" / "build" / "secureboot-keys"
ROOT_PROMPT = "root@mawax:/root# "


class SerialClient:
    def __init__(self, sock: socket.socket) -> None:
        self.sock = sock
        self.sock.settimeout(0.25)
        self.buf = ""

    def wait_for(self, marker: str, timeout: float = 30.0) -> str:
        deadline = time.monotonic() + timeout
        start_len = len(self.buf)
        while time.monotonic() < deadline:
            if marker in self.buf[start_len:] or marker in self.buf:
                return self.buf
            try:
                chunk = self.sock.recv(4096)
                if chunk:
                    self.buf += chunk.decode("utf-8", errors="replace")
            except socket.timeout:
                pass
        raise TimeoutError(f"Timed out waiting for {marker!r}; tail={self.buf[-400:]!r}")

    def send_cmd(self, cmd: str, wait_marker: str = ROOT_PROMPT, timeout: float = 20.0) -> str:
        before = len(self.buf)
        self.sock.sendall((cmd + "\n").encode("utf-8"))
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if wait_marker in self.buf[before:]:
                return self.buf[before:]
            try:
                chunk = self.sock.recv(4096)
                if chunk:
                    self.buf += chunk.decode("utf-8", errors="replace")
            except socket.timeout:
                pass
        raise TimeoutError(f"Timed out after cmd {cmd!r}; tail={self.buf[before:][-400:]!r}")


def main() -> int:
    iso = ISO_DEFAULT
    rootfs_src = ROOTFS_DEFAULT
    keys_dir = KEYS_DIR_DEFAULT
    artifacts = ARTIFACT_DIR / "artifacts"
    artifacts.mkdir(parents=True, exist_ok=True)

    ovmf_code, ovmf_vars_tpl = detect_ovmf_secboot()
    qemu = qemu_executable()
    started = time.monotonic()

    class _Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            body = b"MAWAX-HTTP-OK"
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        def log_message(self, fmt: str, *args: object) -> None:
            return

    httpd = http.server.HTTPServer(("127.0.0.1", 0), _Handler)
    http_port = httpd.server_address[1]
    http_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    http_thread.start()

    class _TlsHandler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            body = b"MAWAX-TLS-OK"
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        def log_message(self, fmt: str, *args: object) -> None:
            return

    with tempfile.TemporaryDirectory(prefix="mawax-net-test-") as td:
        tmp = Path(td)
        vars_path = tmp / "OVMF_VARS.fd"
        make_secureboot_vars(vars_path, ovmf_vars_tpl, keys_dir)
        rootfs_copy = tmp / "rootfs.ext4"
        shutil.copy2(rootfs_src, rootfs_copy)
        cert_pem = tmp / "tls.crt"
        key_pem = tmp / "tls.key"
        subprocess.run(
            ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
             "-keyout", str(key_pem), "-out", str(cert_pem),
             "-days", "1", "-subj", "/CN=10.0.2.2"],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        httpsd = http.server.HTTPServer(("127.0.0.1", 0), _TlsHandler)
        tls_ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls_ctx.load_cert_chain(certfile=str(cert_pem), keyfile=str(key_pem))
        httpsd.socket = tls_ctx.wrap_socket(httpsd.socket, server_side=True)
        https_port = httpsd.server_address[1]
        threading.Thread(target=httpsd.serve_forever, daemon=True).start()
        serial_sock_path = tmp / "serial.sock"
        monitor_sock_path = tmp / "monitor.sock"

        cmd = [
            qemu,
            "-name", "MAWAX OS Phase 7B live DHCP/DNS",
            "-machine", "q35",
            *accel_args(),
            "-m", "1024",
            "-smp", "2",
            "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
            "-drive", f"if=pflash,format=raw,file={vars_path}",
            "-drive", f"file={rootfs_copy},if=none,id=mawax-root,format=raw,cache=writeback",
            "-device", "virtio-blk-pci,drive=mawax-root",
            "-vga", "std",
            "-netdev", "user,id=n0",
            "-device", "virtio-net-pci,netdev=n0",
            "-cdrom", str(iso),
            "-boot", "d",
            "-display", "none",
            "-no-reboot",
            "-serial", f"unix:{serial_sock_path},server=on,wait=off",
            "-monitor", f"unix:{monitor_sock_path},server=on,wait=off",
        ]

        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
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
            check("boot: isolated mawax-netd started before seccomp",
                  "started isolated network daemon mawax-netd" in ser.buf and
                  "network policy default-deny active" in ser.buf)

            ser.send_cmd("root", wait_marker="Password: ", timeout=15.0)
            ser.send_cmd("mawax-dev", wait_marker=ROOT_PROMPT, timeout=15.0)

            # Give netd a moment to complete DHCPv4 if still finishing
            status_out = ""
            for _ in range(8):
                status_out = ser.send_cmd("mawax-net status")
                if "status=connected" in status_out:
                    break
                time.sleep(0.5)

            check("dhcp: connected with QEMU slirp IP 10.0.2.15",
                  "status=connected" in status_out and "ip=10.0.2.15" in status_out,
                  status_out.strip().replace("\r", "")[-240:])
            check("dhcp: gateway 10.0.2.2 and DNS 10.0.2.3 configured",
                  "gw=10.0.2.2" in status_out and "dns=10.0.2.3" in status_out)

            resolv_out = ser.send_cmd("cat /etc/resolv.conf")
            check("dns: /etc/resolv.conf populated",
                  "nameserver 10.0.2.3" in resolv_out)

            renew_out = ser.send_cmd("mawax-net renew")
            check("ipc: mawax-net renew via mawax-netd",
                  "OK renewed" in renew_out,
                  renew_out.strip().replace("\r", "")[-120:])

            fetch_out = ser.send_cmd(f"mawax-net fetch 10.0.2.2 {http_port} /hello")
            fetch_body = ser.send_cmd("cat /run/mawax/net.fetch")
            check("http: real TCP HTTP/1.1 fetch via mawax-netd",
                  "HTTP/1.0 200 OK" in fetch_out and "MAWAX-HTTP-OK" in fetch_body,
                  fetch_out.strip().replace("\r", "")[-120:])

            https_out = ser.send_cmd(f"mawax-net https 10.0.2.2 {https_port} /secure --insecure-test", timeout=25.0)
            https_body = ser.send_cmd("cat /run/mawax/net.fetch")
            check("https: real TLS 1.2/1.3 encrypted fetch via mbedTLS + musl runtime",
                  ("TLSv1.3" in https_out or "TLSv1.2" in https_out) and "MAWAX-TLS-OK" in https_body,
                  https_out.strip().replace("\r", "")[-120:])

            probe_out = ser.send_cmd("mawax-probe")
            check("security: userland default-deny seccomp-BPF preserved (socket EPERM)",
                  "socket=blocked errno=1" in probe_out,
                  probe_out.strip().replace("\r", "")[-160:])

            s.close()
            write_text(artifacts / "m7b-net-serial.log", ser.buf)
        finally:
            stop_qemu(proc, monitor_sock_path)
            httpd.shutdown()
            httpsd.shutdown()

    elapsed = round(time.monotonic() - started, 2)
    passed = all(c["ok"] for c in checks) and len(checks) >= 6
    report = {
        "passed": passed,
        "elapsed_s": elapsed,
        "checks": checks,
    }
    write_text(artifacts / "m7b-net-test.json", json.dumps(report, indent=2) + "\n")
    print(f"\nPhase 7B live DHCP/DNS test: {'PASS' if passed else 'FAIL'} ({sum(c['ok'] for c in checks)}/{len(checks)} in {elapsed}s)")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

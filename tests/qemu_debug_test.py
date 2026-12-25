#!/usr/bin/env python3
"""Automated GDB debug verification for NEXORA OS Phase 2 (M2).

Starts the signed M2 ISO under QEMU/OVMF with Secure Boot enabled (NEXORA
development PK/KEK/db enrolled) and a persistent-rootfs copy attached, with
the QEMU gdbstub enabled and the virtual CPU paused at reset. Connects GDB
with the unstripped kernel vmlinux, sets hardware breakpoints on
start_kernel and kernel_init, and verifies that the running kernel reaches
both symbols at the addresses recorded in build/kernel/System.map.

The kernel is built without KASLR (CONFIG_RANDOMIZE_BASE is not set), so
symbol addresses are deterministic; the script fails if that changes.
"""

from __future__ import annotations

import argparse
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

REPO_ROOT = Path(__file__).resolve().parent.parent
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "nexora.iso"
SYSMAP_DEFAULT = ARTIFACT_DIR / "kernel" / "System.map"
CONFIG_DEFAULT = ARTIFACT_DIR / "kernel" / "config"
VMLINUX_DEFAULT = ARTIFACT_DIR / "kernel" / "vmlinux"
ROOTFS_DEFAULT = ARTIFACT_DIR / "nexora-rootfs-shell.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "nexora-os" / "build" / "secureboot-keys"

PK_GUID = "4e45584f-5241-0001-0001-000000000001"
KEK_GUID = "4e45584f-5241-0002-0002-000000000002"
DB_GUID = "4e45584f-5241-0003-0003-000000000003"

BREAKPOINT_TARGETS = ["start_kernel", "kernel_init"]


def log(message: str) -> None:
    print(f"[nexora-debug] {message}", flush=True)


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


def qemu_executable() -> str:
    path = shutil.which("qemu-system-x86_64")
    if path:
        return path
    raise RuntimeError("qemu-system-x86_64 not found; run scripts/setup-wsl.sh")


def gdb_executable() -> str:
    path = shutil.which("gdb")
    if path:
        return path
    raise RuntimeError("gdb not found; run scripts/setup-wsl.sh")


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


def free_tcp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def wait_for_port(port: int, timeout: float = 15.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
            sock.settimeout(0.5)
            try:
                sock.connect(("127.0.0.1", port))
                return
            except OSError:
                time.sleep(0.1)
    raise RuntimeError(f"QEMU gdbstub did not start listening on 127.0.0.1:{port}")


def symbol_address(system_map: Path, name: str) -> int:
    pattern = re.compile(rf"^([0-9a-fA-F]{{16}})\s+[tTwW]\s+{re.escape(name)}$")
    with system_map.open("r", encoding="utf-8") as handle:
        for line in handle:
            match = pattern.match(line.strip())
            if match:
                return int(match.group(1), 16)
    raise RuntimeError(f"symbol {name!r} not found in {system_map}")


def kallsyms_disabled_check(config_path: Path) -> None:
    if not config_path.is_file():
        return
    text = config_path.read_text(encoding="utf-8", errors="replace")
    if re.search(r"^CONFIG_RANDOMIZE_BASE=y$", text, re.MULTILINE):
        raise RuntimeError(
            "CONFIG_RANDOMIZE_BASE=y changes symbol addresses; Phase 1 debugging requires "
            "a deterministic image (or a KASLR-aware debugger)"
        )


def gdb_script(port: int, addresses: dict[str, int]) -> str:
    lines = [
        "set pagination off",
        "set confirm off",
        "set breakpoint pending off",
        f"target remote 127.0.0.1:{port}",
    ]
    for index, name in enumerate(BREAKPOINT_TARGETS):
        addr = addresses[name]
        if index > 0:
            # The previous hardware breakpoint has already been consumed.
            lines.append("delete breakpoints")
        lines += [
            f"hbreak *0x{addr:x}",
            "continue",
            f'printf "NEXORA_BREAK {name} rip=0x%lx expected=0x{addr:x}\\n", $rip',
            "if $rip != 0x%x" % addr,
            f'  printf "NEXORA_MISMATCH {name}\\n"',
            "  detach",
            "  quit 1",
            "end",
        ]
    lines += [
        'printf "NEXORA_DEBUG_OK\\n"',
        "detach",
        "quit 0",
    ]
    return "\n".join(lines) + "\n"


def write_text(path: Path, text: str) -> None:
    path.write_text(text, encoding="utf-8", newline="\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--vmlinux", type=Path, default=VMLINUX_DEFAULT)
    parser.add_argument("--system-map", type=Path, default=SYSMAP_DEFAULT)
    parser.add_argument("--config", type=Path, default=CONFIG_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DEFAULT)
    parser.add_argument("--keys-dir", type=Path,
                        default=Path(os.environ.get("NEXORA_KEY_DIR", str(KEYS_DIR_DEFAULT))))
    parser.add_argument("--memory", type=int, default=int(os.environ.get("NEXORA_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    parser.add_argument("--gdb-timeout", type=float, default=float(os.environ.get("NEXORA_DEBUG_TIMEOUT", "120")))
    args = parser.parse_args()

    for label, path in (
        ("ISO", args.iso),
        ("vmlinux", args.vmlinux),
        ("System.map", args.system_map),
        ("rootfs", args.rootfs),
    ):
        if not path.is_file():
            log(f"FAIL: {label} not found: {path}")
            return 2

    kallsyms_disabled_check(args.config)
    addresses = {name: symbol_address(args.system_map, name) for name in BREAKPOINT_TARGETS}
    for name, addr in addresses.items():
        log(f"symbol {name} = 0x{addr:016x}")

    qemu = qemu_executable()
    gdb = gdb_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-gdb-"))
    qemu_log_path = temp_dir / "qemu.log"
    serial_path = temp_dir / "serial.log"
    gdb_commands = temp_dir / "nexora.gdb"
    port = free_tcp_port()

    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())
    rootfs_copy = temp_dir / "rootfs.ext4"
    shutil.copyfile(args.rootfs, rootfs_copy)

    cmd: list[str] = [
        qemu,
        "-name", "NEXORA OS Phase 2 debug test",
        "-machine", "q35",
        *accel_args(),
        "-m", str(args.memory),
        "-smp", str(args.cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs_copy},if=none,id=nexora-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=nexora-root",
        "-vga", "std",
        "-nic", "none",
        "-cdrom", str(args.iso),
        "-boot", "d",
        "-display", "none",
        "-serial", f"file:{serial_path}",
        "-gdb", f"tcp:127.0.0.1:{port}",
        "-S",
    ]

    script_text = gdb_script(port, addresses)
    write_text(gdb_commands, script_text)

    # vmlinux is passed as a separate argv entry so paths containing spaces
    # (for example ".../NEXORA OS/build/kernel/vmlinux") work without quoting.
    gdb_cmd = [
        gdb,
        "-q",
        "-nx",
        "-batch",
        "-x", str(gdb_commands),
        str(args.vmlinux.resolve()),
    ]

    log(f"Starting QEMU paused with gdbstub on 127.0.0.1:{port} (Secure Boot OVMF, {args.memory} MB RAM, {args.cpus} vCPU)")
    proc: subprocess.Popen[bytes] | None = None
    gdb_out = ""
    gdb_failed: str | None = None
    started = time.monotonic()
    try:
        with qemu_log_path.open("wb") as qemu_log:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=qemu_log,
                stderr=subprocess.STDOUT,
            )

            wait_for_port(port)

            log("Connecting GDB and resuming the virtual CPU")
            try:
                gdb_run = subprocess.run(
                    gdb_cmd,
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    timeout=args.gdb_timeout,
                    check=False,
                )
                gdb_out = gdb_run.stdout.decode("utf-8", errors="replace")
                if gdb_run.returncode != 0:
                    gdb_failed = f"gdb exited with code {gdb_run.returncode}"
            except subprocess.TimeoutExpired as exc:
                partial = exc.stdout or b""
                gdb_out = partial.decode("utf-8", errors="replace") if isinstance(partial, bytes) else str(partial)
                gdb_failed = f"gdb timed out after {args.gdb_timeout:.0f}s waiting for breakpoints"

        elapsed = time.monotonic() - started
        serial_text = ""
        if serial_path.is_file():
            serial_text = serial_path.read_text(encoding="utf-8", errors="replace")

        hits: dict[str, str] = {}
        failure_reasons: list[str] = []
        if gdb_failed:
            failure_reasons.append(gdb_failed)
        for name in BREAKPOINT_TARGETS:
            pattern = re.compile(rf"^NEXORA_BREAK {re.escape(name)} rip=0x([0-9a-f]+) expected=0x([0-9a-f]+)$", re.MULTILINE)
            match = pattern.search(gdb_out)
            if match:
                hits[name] = f"0x{match.group(1)}"
                if int(match.group(1), 16) != addresses[name]:
                    failure_reasons.append(f"{name} stopped at 0x{match.group(1)} instead of 0x{addresses[name]:x}")
            else:
                failure_reasons.append(f"breakpoint {name} was not reached")
        if "NEXORA_DEBUG_OK" not in gdb_out:
            failure_reasons.append("GDB did not report NEXORA_DEBUG_OK")

        passed = not failure_reasons

        write_text(result_dir / "m2-debug-gdb.log", gdb_out)
        write_text(result_dir / "m2-debug-serial.log", serial_text)
        qemu_log_text = qemu_log_path.read_text(encoding="utf-8", errors="replace") if qemu_log_path.exists() else ""
        write_text(result_dir / "m2-debug-qemu.log", qemu_log_text)
        summary = {
            "test": "NEXORA OS Phase 2 M2 GDB debug (Secure Boot OVMF)",
            "passed": passed,
            "elapsed_seconds": round(elapsed, 2),
            "iso": str(args.iso),
            "vmlinux": str(args.vmlinux),
            "gdbstub": f"127.0.0.1:{port}",
            "breakpoints": {
                name: {
                    "expected": f"0x{addresses[name]:x}",
                    "observed": hits.get(name),
                    "hit": name in hits,
                }
                for name in BREAKPOINT_TARGETS
            },
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m2-debug-test.json", json.dumps(summary, indent=2) + "\n")

        log("")
        log("GDB output:")
        log("-" * 60)
        for line in gdb_out.splitlines():
            log(f"  {line}")
        log("-" * 60)
        log(f"Evidence: {result_dir / 'm2-debug-gdb.log'}")
        log(f"          {result_dir / 'm2-debug-test.json'}")

        if passed:
            log(f"PASS: GDB breakpoints verified in {elapsed:.1f}s")
            return 0

        log("FAIL: GDB debug verification failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        if qemu_log_text.strip():
            log("QEMU log (tail):")
            for line in qemu_log_text.splitlines()[-15:]:
                log(f"  {line}")
        return 1
    finally:
        if proc is not None and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001 - test CLI should report a clean failure
        log(f"FAIL: {exc}")
        sys.exit(1)

#!/usr/bin/env python3
"""NEXORA SDK application builder (Phase 4).

Compiles a freestanding NEXORA application from its app manifest with the
NEXORA userspace runtime, generates its sandbox profile, and packages the
binary, profile and data files as a signed, deterministic NXPKG2 .nxp
package via scripts/build-packages.py.

Usage:
  build_app.py <app.json> <out-dir> [--signing-key PATH]

Manifest fields:
  name, version, app, source (relative to the manifest), optional arch
  binary (default /usr/libexec/nexora-apps/<app>)
  profile (default /etc/nexora/apps/<app>.conf)
  ro (list), rw (list), files (list of path/mode/text/base64/file)
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
BUILD_PACKAGES = REPO_ROOT / "scripts" / "build-packages.py"
DEFAULT_KEY = Path.home() / ".cache" / "nexora-os" / "build" / "update-keys" / "update.key"


def fail(message: str) -> "None":
    print(f"[nexora-sdk] ERROR: {message}", file=sys.stderr)
    raise SystemExit(1)


def compile_app(source: Path, output: Path, version: str) -> None:
    gcc = shutil.which("gcc")
    if gcc is None:
        fail("gcc not found")
    cmd = [
        gcc,
        "-std=gnu11",
        "-Os",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-ffreestanding",
        "-fno-builtin",
        "-fno-stack-protector",
        "-fno-asynchronous-unwind-tables",
        "-fno-unwind-tables",
        "-fno-ident",
        "-fno-pic",
        "-fno-pie",
        "-mno-red-zone",
        "-nostdlib",
        "-nostartfiles",
        "-static",
        "-no-pie",
        "-Wl,--build-id=none",
        "-Wl,-e,_start",
        "-I", str(REPO_ROOT / "system" / "include"),
        "-I", str(REPO_ROOT / "tools" / "nexora-sdk" / "include"),
        f'-DNEXORA_APP_VERSION="{version}"',
        "-o", str(output),
        str(source),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        fail(f"compile failed for {source}:\n{proc.stdout}{proc.stderr}")

    nm = subprocess.run(
        ["nm", "-u", str(output)], capture_output=True, text=True, check=False
    )
    if nm.returncode != 0 or nm.stdout.strip():
        fail(f"freestanding audit failed (undefined symbols):\n{nm.stdout}{nm.stderr}")
    readelf = subprocess.run(
        ["readelf", "-l", str(output)], capture_output=True, text=True, check=False
    )
    if readelf.returncode != 0 or "INTERP" in readelf.stdout:
        fail("freestanding audit failed: dynamic loader requested")
    header = subprocess.run(
        ["readelf", "-h", str(output)], capture_output=True, text=True, check=False
    )
    if header.returncode != 0 or "ELF64" not in header.stdout:
        fail("freestanding audit failed: not an ELF64 executable")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    parser.add_argument("out_dir", type=Path)
    parser.add_argument("--signing-key", type=Path,
                        default=Path(os.environ.get("NEXORA_UPDATE_KEY", str(DEFAULT_KEY))))
    args = parser.parse_args()

    manifest_path = args.manifest.resolve()
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read manifest {manifest_path}: {exc}")

    try:
        name = manifest["name"]
        version = manifest["version"]
        app = manifest["app"]
        source = (manifest_path.parent / manifest["source"]).resolve()
        arch = manifest.get("arch", "x86_64")
        binary = manifest.get("binary", f"/usr/libexec/nexora-apps/{app}")
        profile = manifest.get("profile", f"/etc/nexora/apps/{app}.conf")
        ro = list(manifest.get("ro", []))
        rw = list(manifest.get("rw", []))
        data_files = list(manifest.get("files", []))
    except KeyError as exc:
        fail(f"manifest missing required field: {exc}")

    if not source.is_file():
        fail(f"application source not found: {source}")
    if not args.signing_key.is_file():
        fail(f"signing key not found: {args.signing_key}")

    temp_dir = Path(tempfile.mkdtemp(prefix="nexora-sdk-app-"))
    try:
        binary_out = temp_dir / app
        compile_app(source, binary_out, version)

        profile_lines = [
            f"# NEXORA app profile: {app}",
            f"name={app}",
            f"exec={binary}",
        ]
        profile_lines.extend(f"ro={path}" for path in ro)
        profile_lines.extend(f"rw={path}" for path in rw)
        profile_text = "\n".join(profile_lines) + "\n"

        files = [
            {"path": binary, "mode": "0755", "file": str(binary_out)},
            {"path": profile, "mode": "0644", "text": profile_text},
        ]
        for entry in data_files:
            files.append(dict(entry))

        spec = {
            "packages": [
                {
                    "name": name,
                    "version": version,
                    "arch": arch,
                    "files": files,
                }
            ]
        }
        spec_path = temp_dir / "package-spec.json"
        spec_path.write_text(json.dumps(spec, indent=2) + "\n", encoding="utf-8")

        args.out_dir.mkdir(parents=True, exist_ok=True)
        proc = subprocess.run(
            [
                sys.executable, str(BUILD_PACKAGES),
                "--spec", str(spec_path),
                "--out", str(args.out_dir.resolve()),
                "--signing-key", str(args.signing_key.resolve()),
            ],
            capture_output=True, text=True, check=False,
        )
        if proc.returncode != 0:
            fail(f"package build failed:\n{proc.stdout}{proc.stderr}")
        print(f"[nexora-sdk] Built signed app {app} {version} from {manifest_path.name}")
        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())

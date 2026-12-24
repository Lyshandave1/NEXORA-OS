#!/usr/bin/env python3
"""Deterministic builder for signed NEXORA .nxp packages (Phase 4).

Output is byte-for-byte reproducible: entries are sorted by path, there are
no timestamps/owner fields, the payload digest is BLAKE2b-256, and the
Ed25519 signature (OpenSSL at build time, RFC 8032 deterministic) covers the
whole package body. Host build-time hashing is the reference; the guest
nexora-pkg / nexora-update verify the signature with pinned TweetNaCl and the
digest with the pinned upstream BLAKE2b implementation.

Two input modes:
  * default built-in system demo package nexora-hello 1.0
  * --spec FILE: JSON describing packages and their files (used by the
    NEXORA SDK build-app script and the update fixture builder).
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nxp_format import PKG_MAGIC, build_package  # noqa: E402

DEFAULT_KEY = Path.home() / ".cache" / "nexora-os" / "build" / "update-keys" / "update.key"

PACKAGES = [
    {
        "name": "nexora-hello",
        "version": "1.0",
        "arch": "x86_64",
        "files": [
            ("/usr/share/nexora/hello.txt", 0o644,
             b"Hello from the NEXORA package manager.\n"),
            ("/usr/share/nexora/pkg-version.txt", 0o644,
             b"nexora-hello 1.0\n"),
        ],
    },
]


def spec_files(spec_path: Path, entry: dict) -> list[tuple[str, int, bytes]]:
    files = []
    for item in entry["files"]:
        path = item["path"]
        mode = item.get("mode", 0o644)
        if isinstance(mode, str):
            mode = int(mode, 8)
        if "text" in item:
            data = item["text"].encode("utf-8")
        elif "base64" in item:
            data = base64.b64decode(item["base64"])
        elif "file" in item:
            src = Path(item["file"])
            if not src.is_absolute():
                src = (spec_path.parent / src).resolve()
            data = src.read_bytes()
        else:
            raise ValueError(f"file entry for {path} has no content source")
        files.append((path, int(mode), data))
    return files


def load_spec(spec_path: Path) -> list[dict]:
    spec = json.loads(spec_path.read_text(encoding="utf-8"))
    packages = []
    for entry in spec["packages"]:
        packages.append(
            {
                "name": entry["name"],
                "version": entry["version"],
                "arch": entry.get("arch", "x86_64"),
                "files": spec_files(spec_path, entry),
            }
        )
    return packages


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--spec", type=Path, default=None)
    parser.add_argument(
        "--signing-key", type=Path,
        default=Path(os.environ.get("NEXORA_UPDATE_KEY", str(DEFAULT_KEY))),
    )
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    key = args.signing_key
    if not key.is_file():
        print(f"[nexora] ERROR: signing key not found: {key}", file=sys.stderr)
        return 2

    packages = load_spec(args.spec.resolve()) if args.spec else PACKAGES
    manifest = []
    for pkg in packages:
        blob, digest = build_package(
            pkg["name"], pkg["version"], pkg["arch"], pkg["files"], key
        )
        filename = f"{pkg['name']}-{pkg['version']}.nxp"
        (args.out / filename).write_bytes(blob)
        manifest.append(
            {
                "name": pkg["name"],
                "version": pkg["version"],
                "arch": pkg["arch"],
                "file": filename,
                "bytes": len(blob),
                "signature": "ed25519",
                "payload_digest_blake2b_256": digest,
                "files": [entry[0] for entry in sorted(pkg["files"])],
            }
        )

    (args.out / "manifest.json").write_text(
        json.dumps({"format": "NXPKG2", "packages": manifest}, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    print(f"[nexora] Built {len(manifest)} signed reproducible .nxp package(s) in {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

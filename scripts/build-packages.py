#!/usr/bin/env python3
"""Deterministic builder for NEXORA .nxp packages (Phase 3 M3).

The output is byte-for-byte reproducible: entries are sorted by path, there
are no timestamps/uid/gid fields, and the payload digest is BLAKE2b-256
(Python hashlib is the host build-time reference; the guest nexora-pkg
verifies the same digest with the pinned upstream BLAKE2b implementation).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

MAGIC = b"NXPKG1\n\0"

PACKAGES = [
    {
        "name": "nexora-hello",
        "version": "1.0",
        "arch": "x86_64",
        "files": [
            (
                "/usr/share/nexora/hello.txt",
                0o644,
                b"Hello from the NEXORA package manager.\n",
            ),
            (
                "/usr/share/nexora/pkg-version.txt",
                0o644,
                b"nexora-hello 1.0\n",
            ),
        ],
    },
]


def build_package(pkg: dict) -> tuple[bytes, str]:
    files = sorted(pkg["files"], key=lambda item: item[0].encode("ascii"))
    payload = bytearray()
    for path, mode, data in files:
        path_bytes = path.encode("ascii")
        if len(path_bytes) == 0 or len(path_bytes) > 0xFFFF:
            raise ValueError(f"invalid path length: {path!r}")
        payload += struct.pack(">HHQ", len(path_bytes), mode, len(data))
        payload += path_bytes
        payload += data

    digest = hashlib.blake2b(bytes(payload), digest_size=32).digest()
    name = pkg["name"].encode("ascii")
    version = pkg["version"].encode("ascii")
    arch = pkg["arch"].encode("ascii")
    header = (
        MAGIC
        + struct.pack(
            ">HHHHIQ",
            len(name),
            len(version),
            len(arch),
            0,
            len(files),
            len(payload),
        )
        + digest
    )
    if len(header) != 60:
        raise AssertionError("unexpected .nxp header size")
    return header + name + version + arch + bytes(payload), digest.hex()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    manifest = []
    for pkg in PACKAGES:
        blob, digest = build_package(pkg)
        filename = f"{pkg['name']}-{pkg['version']}.nxp"
        path = args.out / filename
        path.write_bytes(blob)
        manifest.append(
            {
                "name": pkg["name"],
                "version": pkg["version"],
                "arch": pkg["arch"],
                "file": filename,
                "bytes": len(blob),
                "payload_digest_blake2b_256": digest,
                "files": [entry[0] for entry in sorted(pkg["files"])],
            }
        )

    manifest_path = args.out / "manifest.json"
    manifest_path.write_text(
        json.dumps({"format": "NXPKG1", "packages": manifest}, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    print(
        f"[nexora] Built {len(manifest)} reproducible .nxp package(s) in {args.out}",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Build a signed, deterministic NEXORA update bundle (.nxu, Phase 4).

The bundle embeds complete signed NXPKG2 packages and is itself signed with
the NEXORA development Ed25519 update key. Also emits tampered fixtures used
for negative verification (a byte-flipped bundle and byte-flipped packages).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nxp_format import build_update  # noqa: E402

DEFAULT_KEY = Path.home() / ".cache" / "nexora-os" / "build" / "update-keys" / "update.key"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--signing-key", type=Path,
                        default=Path(os.environ.get("NEXORA_UPDATE_KEY", str(DEFAULT_KEY))))
    parser.add_argument("--package", type=Path, action="append", default=[])
    parser.add_argument("--tamper-package", type=Path, action="append", default=[])
    args = parser.parse_args()
    if not args.package:
        parser.error("at least one --package is required")
    if not args.signing_key.is_file():
        print(f"[nexora] ERROR: signing key not found: {args.signing_key}", file=sys.stderr)
        return 2

    args.out.mkdir(parents=True, exist_ok=True)
    packages = []
    for path in args.package:
        blob = path.read_bytes()
        packages.append((path.name, blob))
    bundle = build_update(args.version, packages, args.signing_key)
    bundle_name = f"nexora-update-{args.version}.nxu"
    (args.out / bundle_name).write_bytes(bundle)

    tampered_bundle = bytearray(bundle)
    tampered_bundle[-1] ^= 0x01
    tampered_name = f"nexora-update-{args.version}-tampered.nxu"
    (args.out / tampered_name).write_bytes(bytes(tampered_bundle))

    tampered_packages = []
    for path in args.tamper_package:
        blob = bytearray(path.read_bytes())
        blob[-1] ^= 0x01
        name = f"{path.stem}-tampered{path.suffix}"
        (args.out / name).write_bytes(bytes(blob))
        tampered_packages.append(name)

    manifest = {
        "format": "NXUPD1",
        "version": args.version,
        "file": bundle_name,
        "bytes": len(bundle),
        "sha256": hashlib.sha256(bundle).hexdigest(),
        "signature": "ed25519",
        "packages": [name for name, _ in sorted(packages)],
        "package_sha256": {
            name: hashlib.sha256(blob).hexdigest() for name, blob in sorted(packages)
        },
        "tampered_bundle": tampered_name,
        "tampered_packages": tampered_packages,
    }
    (args.out / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n"
    )
    print(
        f"[nexora] Built signed update bundle {bundle_name} ({len(bundle)} bytes, "
        f"{len(packages)} packages) in {args.out}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

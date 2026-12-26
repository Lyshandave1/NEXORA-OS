#!/usr/bin/env python3
"""Sign a TypeScript-compiled NEXORA UI payload into a deterministic NXUI2 bundle."""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from nxp_format import sign_ed25519  # noqa: E402

UI_MAGIC = b"NXUI2\n\0\0"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--payload", type=Path, required=True)
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--tampered-out", type=Path, required=True)
    args = parser.parse_args()

    payload = args.payload.read_bytes()
    digest = hashlib.blake2b(payload, digest_size=32).digest()
    header = (
        UI_MAGIC
        + struct.pack(">IIIIII", 8, 1, 8, 4, 10, len(payload))
        + digest
    )
    assert len(header) == 64
    body = header + payload
    sig = sign_ed25519(args.key, body)
    signed = sig + body

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(signed)

    tampered = bytearray(signed)
    tampered[-1] ^= 0x01
    args.tampered_out.write_bytes(bytes(tampered))

    print(
        f"[nexora-ui] Signed NXUI2 bundle: {args.out} ({len(signed)} bytes, "
        f"blake2b={digest.hex()[:16]}...)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""NEXORA Phase 4 signed container formats: .nxp packages and .nxu updates.

All containers are deterministic (no timestamps, sorted entries, fixed
big-endian layouts) and carry an Ed25519 signature (64 bytes, RFC 8032) as
their first 64 bytes, covering the remaining body bytes. Signing at build
time uses OpenSSL 3 with an Ed25519 development key from the WSL build cache;
verification inside NEXORA uses the pinned public-domain TweetNaCl reference
implementation (no custom cryptography on either side).

NXPKG2 body (all integers big-endian):
  header (60 bytes):
    0  magic[8]        "NXPKG2\\n\\0"
    8  name_len    u16
    10 version_len u16
    12 arch_len    u16
    14 reserved    u16 (0)
    16 file_count  u32
    20 payload_len u64
    28 payload_digest[32]  BLAKE2b-256 of payload
  then name, version, arch bytes
  payload: file_count entries sorted by path (ASCII):
    path_len u16, mode u16, data_len u64, path bytes, data bytes

NXUPD1 body:
  magic[8] "NXUPD1\\n\\0"
  u16 version_len
  u16 reserved (0)
  u32 package_count
  version bytes
  repeated package_count entries sorted by file name:
    u32 name_len
    u64 nxp_len
    name bytes (package file name)
    nxp bytes (a complete signed NXPKG2 package)
"""

from __future__ import annotations

import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path

SIG_LEN = 64
PKG_MAGIC = b"NXPKG2\n\0"
PKG_HEADER_LEN = 60
UPDATE_MAGIC = b"NXUPD1\n\0"


def sign_ed25519(key_path: Path, message: bytes) -> bytes:
    """Produce a deterministic 64-byte Ed25519 signature with OpenSSL 3."""
    with tempfile.TemporaryDirectory(prefix="nexora-sign-") as td:
        msg_file = Path(td) / "message"
        sig_file = Path(td) / "signature"
        msg_file.write_bytes(message)
        proc = subprocess.run(
            [
                "openssl", "pkeyutl", "-sign", "-rawin",
                "-inkey", str(key_path),
                "-in", str(msg_file),
                "-out", str(sig_file),
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        if proc.returncode != 0:
            raise RuntimeError(f"openssl Ed25519 signing failed: {proc.stderr}")
        signature = sig_file.read_bytes()
    if len(signature) != SIG_LEN:
        raise RuntimeError(f"unexpected Ed25519 signature length {len(signature)}")
    return signature


def verify_ed25519(pub_pem_path: Path, message: bytes, signature: bytes) -> bool:
    """Verify a signature with OpenSSL (host-side tests only)."""
    with tempfile.TemporaryDirectory(prefix="nexora-verify-") as td:
        msg_file = Path(td) / "message"
        sig_file = Path(td) / "signature"
        msg_file.write_bytes(message)
        sig_file.write_bytes(signature)
        proc = subprocess.run(
            [
                "openssl", "pkeyutl", "-verify", "-rawin", "-pubin",
                "-inkey", str(pub_pem_path),
                "-in", str(msg_file),
                "-sigfile", str(sig_file),
            ],
            capture_output=True,
            text=True,
            check=False,
        )
    return proc.returncode == 0


def build_package(name: str, version: str, arch: str,
                  files: list[tuple[str, int, bytes]],
                  signing_key: Path) -> tuple[bytes, str]:
    """Build one signed, deterministic NXPKG2 package.

    files: list of (absolute path, mode, data bytes). Returns (blob, digest).
    """
    ordered = sorted(files, key=lambda item: item[0].encode("ascii"))
    if not ordered:
        raise ValueError("package needs at least one file")
    payload = bytearray()
    for path, mode, data in ordered:
        path_bytes = path.encode("ascii")
        if len(path_bytes) == 0 or len(path_bytes) > 0xFFFF:
            raise ValueError(f"invalid path length: {path!r}")
        payload += struct.pack(">HHQ", len(path_bytes), mode & 0o777, len(data))
        payload += path_bytes
        payload += data

    digest = hashlib.blake2b(bytes(payload), digest_size=32).digest()
    name_b = name.encode("ascii")
    version_b = version.encode("ascii")
    arch_b = arch.encode("ascii")
    if not name_b or not version_b or not arch_b:
        raise ValueError("name, version and arch must be non-empty")
    header = (
        PKG_MAGIC
        + struct.pack(
            ">HHHHIQ",
            len(name_b), len(version_b), len(arch_b), 0,
            len(ordered), len(payload),
        )
        + digest
    )
    if len(header) != PKG_HEADER_LEN:
        raise AssertionError("unexpected .nxp header size")
    body = header + name_b + version_b + arch_b + bytes(payload)
    signature = sign_ed25519(signing_key, body)
    return signature + body, digest.hex()


def build_update(version: str, packages: list[tuple[str, bytes]],
                 signing_key: Path) -> bytes:
    """Build a signed, deterministic NXUPD1 update bundle."""
    ordered = sorted(packages, key=lambda item: item[0].encode("ascii"))
    if not ordered:
        raise ValueError("update bundle needs at least one package")
    version_b = version.encode("ascii")
    body = bytearray(
        UPDATE_MAGIC + struct.pack(">HHI", len(version_b), 0, len(ordered))
        + version_b
    )
    for filename, blob in ordered:
        filename_b = filename.encode("ascii")
        if len(blob) == 0:
            raise ValueError(f"empty package in bundle: {filename}")
        body += struct.pack(">IQ", len(filename_b), len(blob))
        body += filename_b
        body += blob
    signature = sign_ed25519(signing_key, bytes(body))
    return signature + bytes(body)

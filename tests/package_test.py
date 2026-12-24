#!/usr/bin/env python3
"""Host-side reproducibility and signature test for NEXORA .nxp packages (M4).

Builds the signed nexora-hello 1.0 package twice in isolated directories with
scripts/build-packages.py, compares bytes/manifests, checks that the tracked
build output matches a fresh rebuild, verifies the 64-byte Ed25519 signature
(OpenSSL, RFC 8032) and the BLAKE2b-256 payload digest, confirms payload
entries are deterministically sorted, and confirms tampering with either the
signature or payload is detected. Evidence: build/artifacts/m4-package-test.json.
"""

from __future__ import annotations

import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "scripts"))
from nxp_format import PKG_HEADER_LEN, PKG_MAGIC, SIG_LEN, verify_ed25519  # noqa: E402

BUILDER = REPO_ROOT / "scripts" / "build-packages.py"
ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
KEY_DIR = Path(os.environ.get(
    "NEXORA_UPDATE_KEY_DIR",
    str(Path.home() / ".cache" / "nexora-os" / "build" / "update-keys"),
))
SIGNING_KEY = KEY_DIR / "update.key"
PUB_PEM = KEY_DIR / "update.pub.pem"
PKG_NAME = "nexora-hello-1.0.nxp"


def log(message: str) -> None:
    print(f"[nexora-pkg-test] {message}", flush=True)


def build(out_dir: Path) -> None:
    proc = subprocess.run(
        [sys.executable, str(BUILDER), "--out", str(out_dir),
         "--signing-key", str(SIGNING_KEY)],
        capture_output=True, text=True, check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"builder failed ({proc.returncode}): {proc.stdout}{proc.stderr}")


def parse_and_verify(blob: bytes, pub_pem: Path) -> dict:
    if len(blob) < SIG_LEN + PKG_HEADER_LEN:
        raise ValueError("short signed package")
    signature = blob[:SIG_LEN]
    body = blob[SIG_LEN:]
    if not verify_ed25519(pub_pem, body, signature):
        raise ValueError("Ed25519 signature verification failed")
    if body[:8] != PKG_MAGIC:
        raise ValueError("bad package magic")
    name_len, version_len, arch_len, reserved, file_count, payload_len = struct.unpack(
        ">HHHHIQ", body[8:28]
    )
    digest = body[28:60]
    if reserved != 0:
        raise ValueError("reserved header field is not zero")
    meta_end = PKG_HEADER_LEN + name_len + version_len + arch_len
    if meta_end + payload_len != len(body):
        raise ValueError("payload length does not match body size")
    name = body[PKG_HEADER_LEN:PKG_HEADER_LEN + name_len].decode("ascii")
    version = body[PKG_HEADER_LEN + name_len:PKG_HEADER_LEN + name_len + version_len].decode("ascii")
    arch = body[PKG_HEADER_LEN + name_len + version_len:meta_end].decode("ascii")
    payload = body[meta_end:]
    actual = hashlib.blake2b(payload, digest_size=32).digest()
    if actual != digest:
        raise ValueError("payload digest mismatch")

    entries = []
    off = 0
    paths = []
    for _ in range(file_count):
        if off + 12 > len(payload):
            raise ValueError("truncated entry header")
        path_len, mode, data_len = struct.unpack(">HHQ", payload[off:off + 12])
        off += 12
        if off + path_len + data_len > len(payload):
            raise ValueError("truncated entry data")
        path = payload[off:off + path_len].decode("ascii")
        off += path_len
        data = payload[off:off + data_len]
        off += data_len
        paths.append(path)
        entries.append({"path": path, "mode": oct(mode), "bytes": data_len})
    if off != len(payload):
        raise ValueError("trailing bytes after last entry")
    if paths != sorted(paths, key=lambda p: p.encode("ascii")):
        raise ValueError("payload entries are not sorted by path")
    return {
        "name": name,
        "version": version,
        "arch": arch,
        "file_count": file_count,
        "payload_bytes": payload_len,
        "bytes": len(blob),
        "digest": digest.hex(),
        "entries": entries,
        "sha256": hashlib.sha256(blob).hexdigest(),
        "signature_ed25519": signature.hex(),
    }


def main() -> int:
    temp = Path(tempfile.mkdtemp(prefix="nexora-pkg-test-"))
    failure_reasons: list[str] = []
    try:
        if not SIGNING_KEY.is_file() or not PUB_PEM.is_file():
            log(f"FAIL: development signing key missing in {KEY_DIR} (run: make updates)")
            return 1

        out_a = temp / "a"
        out_b = temp / "b"
        build(out_a)
        build(out_b)
        blob_a = (out_a / PKG_NAME).read_bytes()
        blob_b = (out_b / PKG_NAME).read_bytes()
        manifest_a = (out_a / "manifest.json").read_bytes()
        manifest_b = (out_b / "manifest.json").read_bytes()

        if blob_a != blob_b:
            failure_reasons.append("two fresh builds differ byte-for-byte")
        if manifest_a != manifest_b:
            failure_reasons.append("two fresh manifests differ byte-for-byte")
        tracked = ARTIFACT_DIR / "packages" / PKG_NAME
        if not tracked.is_file():
            failure_reasons.append(f"tracked build package missing: {tracked}")
        elif tracked.read_bytes() != blob_a:
            failure_reasons.append("build/packages output differs from fresh rebuild")

        info = parse_and_verify(blob_a, PUB_PEM)
        manifest = json.loads(manifest_a.decode("utf-8"))
        entry = manifest["packages"][0]
        if manifest.get("format") != "NXPKG2":
            failure_reasons.append("manifest does not declare NXPKG2")
        if entry["payload_digest_blake2b_256"] != info["digest"]:
            failure_reasons.append("manifest digest does not match payload header")
        if entry.get("signature") != "ed25519":
            failure_reasons.append("manifest does not declare ed25519 signature")
        if len(entry["files"]) != info["file_count"]:
            failure_reasons.append("manifest file list does not match payload")

        # Tampering with the signature must be detected.
        tampered_sig = bytearray(blob_a)
        tampered_sig[0] ^= 0x01
        try:
            parse_and_verify(bytes(tampered_sig), PUB_PEM)
            failure_reasons.append("tampered Ed25519 signature was not detected")
        except ValueError:
            pass

        # Tampering with the signed payload must be detected.
        tampered_payload = bytearray(blob_a)
        tampered_payload[-1] ^= 0x01
        try:
            parse_and_verify(bytes(tampered_payload), PUB_PEM)
            failure_reasons.append("tampered payload byte was not detected")
        except ValueError:
            pass

        summary = {
            "test": "NEXORA OS M4 signed reproducible .nxp package format",
            "passed": not failure_reasons,
            "format": "NXPKG2",
            "signature": "ed25519 (RFC 8032, 64-byte detached-prefix signature)",
            "package": PKG_NAME,
            "bytes": info["bytes"],
            "signature_bytes": SIG_LEN,
            "payload_bytes": info["payload_bytes"],
            "payload_digest_blake2b_256": info["digest"],
            "sha256": info["sha256"],
            "name": info["name"],
            "version": info["version"],
            "arch": info["arch"],
            "entries": info["entries"],
            "deterministic_rebuild": blob_a == blob_b and manifest_a == manifest_b,
            "signature_verified": True,
            "tamper_signature_detected": not any("Ed25519" in r for r in failure_reasons),
            "tamper_payload_detected": not any("payload byte" in r for r in failure_reasons),
            "failure_reasons": failure_reasons,
        }
        result_dir = ARTIFACT_DIR / "artifacts"
        result_dir.mkdir(parents=True, exist_ok=True)
        (result_dir / "m4-package-test.json").write_text(
            json.dumps(summary, indent=2) + "\n", encoding="utf-8"
        )
        if failure_reasons:
            for reason in failure_reasons:
                log(f"FAIL: {reason}")
            return 1
        log(
            f"PASS: {PKG_NAME} {info['bytes']} bytes, Ed25519 signature verified, "
            f"BLAKE2b-256 {info['digest']}, byte-identical rebuilds, signature/payload tamper detected"
        )
        log(f"Result: {result_dir / 'm4-package-test.json'}")
        return 0
    finally:
        subprocess.run(["rm", "-rf", str(temp)], check=False)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        log(f"FAIL: {exc}")
        sys.exit(1)

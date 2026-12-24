#!/usr/bin/env python3
"""Host-side signed update bundle test for NEXORA OS (Phase 4 / M4).

Builds the SDK sample app (welcome 1.0 and 1.1) and the nexora-hello 1.1
package twice in isolated directories, builds signed NXUPD1 update bundles
with the development Ed25519 key, and verifies:

- byte-identical deterministic rebuilds of app packages, packages and the
  update bundle;
- the bundle Ed25519 signature and every embedded package signature/digest;
- NXUPD1 structure (magic, version, sorted package entries) and package
  filenames/versions;
- the tracked build/apps and build/updates artifacts match fresh rebuilds;
- tampering with the bundle or an embedded package and verifying with a
  wrong public key are all rejected.

Evidence: build/artifacts/m4-update-test.json.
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
sys.path.insert(0, str(REPO_ROOT / "tests"))
from nxp_format import SIG_LEN, UPDATE_MAGIC, verify_ed25519  # noqa: E402
from package_test import parse_and_verify  # noqa: E402

ARTIFACT_DIR = Path(os.environ.get("NEXORA_ARTIFACT_DIR", str(REPO_ROOT / "build")))
KEY_DIR = Path(os.environ.get(
    "NEXORA_UPDATE_KEY_DIR",
    str(Path.home() / ".cache" / "nexora-os" / "build" / "update-keys"),
))
SIGNING_KEY = KEY_DIR / "update.key"
PUB_PEM = KEY_DIR / "update.pub.pem"
BUILD_APP = REPO_ROOT / "tools" / "nexora-sdk" / "build_app.py"
BUILD_PACKAGES = REPO_ROOT / "scripts" / "build-packages.py"
BUILD_UPDATES = REPO_ROOT / "scripts" / "build-updates.py"


def log(message: str) -> None:
    print(f"[nexora-update-test] {message}", flush=True)


def run(cmd: list[str], what: str) -> None:
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        raise RuntimeError(f"{what} failed ({proc.returncode}): {proc.stdout}{proc.stderr}")


def build_app(manifest: Path, out_dir: Path) -> Path:
    run([sys.executable, str(BUILD_APP), str(manifest), str(out_dir),
         "--signing-key", str(SIGNING_KEY)], f"build app {manifest.name}")
    matches = sorted(out_dir.glob("*.nxp"))
    if len(matches) != 1:
        raise RuntimeError(f"expected one app package in {out_dir}, got {matches}")
    return matches[0]


def build_hello_11(out_dir: Path) -> Path:
    run([sys.executable, str(BUILD_PACKAGES),
         "--spec", str(REPO_ROOT / "scripts" / "package-specs" / "nexora-hello-1.1.json"),
         "--out", str(out_dir), "--signing-key", str(SIGNING_KEY)], "build hello 1.1")
    pkg = out_dir / "nexora-hello-1.1.nxp"
    if not pkg.is_file():
        raise RuntimeError("nexora-hello-1.1.nxp was not built")
    return pkg


def build_bundle(packages: list[Path], out_dir: Path) -> Path:
    cmd = [sys.executable, str(BUILD_UPDATES), "--out", str(out_dir),
           "--version", "1.1", "--signing-key", str(SIGNING_KEY)]
    for pkg in packages:
        cmd.extend(["--package", str(pkg)])
    run(cmd, "build update bundle")
    bundle = out_dir / "nexora-update-1.1.nxu"
    if not bundle.is_file():
        raise RuntimeError("nexora-update-1.1.nxu was not built")
    return bundle


def parse_update(blob: bytes, pub_pem: Path) -> dict:
    if len(blob) < SIG_LEN + 16:
        raise ValueError("short update bundle")
    signature, body = blob[:SIG_LEN], blob[SIG_LEN:]
    if not verify_ed25519(pub_pem, body, signature):
        raise ValueError("update bundle Ed25519 signature verification failed")
    if body[:8] != UPDATE_MAGIC:
        raise ValueError("bad update magic")
    version_len, reserved, count = struct.unpack(">HHI", body[8:16])
    if reserved != 0 or version_len == 0 or count == 0:
        raise ValueError("invalid update header")
    pos = 16
    if pos + version_len > len(body):
        raise ValueError("truncated update version")
    version = body[pos:pos + version_len].decode("ascii")
    pos += version_len
    package_names: list[str] = []
    packages: list[dict] = []
    for _ in range(count):
        if pos + 12 > len(body):
            raise ValueError("truncated update package entry")
        name_len, nxp_len = struct.unpack(">IQ", body[pos:pos + 12])
        pos += 12
        if pos + name_len + nxp_len > len(body):
            raise ValueError("truncated update package data")
        filename = body[pos:pos + name_len].decode("ascii")
        pos += name_len
        nxp = body[pos:pos + nxp_len]
        pos += nxp_len
        package_names.append(filename)
        info = parse_and_verify(nxp, pub_pem)
        packages.append({"file": filename, "package": info})
    if pos != len(body):
        raise ValueError("trailing data in update bundle")
    if package_names != sorted(package_names, key=lambda n: n.encode("ascii")):
        raise ValueError("update package entries are not sorted by filename")
    return {
        "version": version,
        "package_count": count,
        "packages": packages,
        "sha256": hashlib.sha256(blob).hexdigest(),
    }


def main() -> int:
    temp = Path(tempfile.mkdtemp(prefix="nexora-update-test-"))
    failure_reasons: list[str] = []
    try:
        if not SIGNING_KEY.is_file() or not PUB_PEM.is_file():
            log(f"FAIL: development signing key missing in {KEY_DIR} (run: make updates)")
            return 1

        results: dict[str, dict[str, Path]] = {}
        for side in ("a", "b"):
            root = temp / side
            apps = root / "apps"
            apps11 = root / "apps11"
            hello = root / "hello11"
            updates = root / "updates"
            for directory in (apps, apps11, hello, updates):
                directory.mkdir(parents=True, exist_ok=True)
            app10 = build_app(REPO_ROOT / "applications" / "welcome" / "app.json", apps)
            app11 = build_app(REPO_ROOT / "applications" / "welcome" / "app-1.1.json", apps11)
            hello11 = build_hello_11(hello)
            bundle = build_bundle([hello11, app11], updates)
            results[side] = {
                "app10": app10, "app11": app11, "hello11": hello11, "bundle": bundle
            }

        a, b = results["a"], results["b"]
        for key in ("app10", "app11", "hello11", "bundle"):
            if a[key].read_bytes() != b[key].read_bytes():
                failure_reasons.append(f"deterministic rebuild differs for {key}")
        for key in ("app10", "app11", "hello11", "bundle"):
            side_manifest = a[key].parent / "manifest.json"
            other_manifest = b[key].parent / "manifest.json"
            if side_manifest.is_file() and other_manifest.is_file():
                if side_manifest.read_bytes() != other_manifest.read_bytes():
                    failure_reasons.append(f"manifest rebuild differs for {key}")

        tracked_app = ARTIFACT_DIR / "apps" / "nexora-app-welcome-1.0.nxp"
        if not tracked_app.is_file():
            failure_reasons.append(f"tracked app package missing: {tracked_app}")
        elif tracked_app.read_bytes() != a["app10"].read_bytes():
            failure_reasons.append("build/apps welcome 1.0 differs from fresh rebuild")

        tracked_bundle = ARTIFACT_DIR / "updates" / "nexora-update-1.1.nxu"
        if not tracked_bundle.is_file():
            failure_reasons.append(f"tracked update bundle missing: {tracked_bundle}")
        elif tracked_bundle.read_bytes() != a["bundle"].read_bytes():
            failure_reasons.append("build/updates bundle differs from fresh rebuild")

        bundle_blob = a["bundle"].read_bytes()
        parsed_bundle = parse_update(bundle_blob, PUB_PEM)
        if parsed_bundle["version"] != "1.1" or parsed_bundle["package_count"] != 2:
            failure_reasons.append("unexpected update version or package count")
        app10_info = parse_and_verify(a["app10"].read_bytes(), PUB_PEM)
        app11_info = parse_and_verify(a["app11"].read_bytes(), PUB_PEM)
        if app10_info["version"] != "1.0" or app11_info["version"] != "1.1":
            failure_reasons.append("app package versions are not 1.0 and 1.1")
        app_paths = [entry["path"] for entry in app11_info["entries"]]
        for required in ("/usr/libexec/nexora-apps/welcome", "/etc/nexora/apps/welcome.conf",
                         "/usr/share/nexora/apps/welcome/message.txt"):
            if required not in app_paths:
                failure_reasons.append(f"app package missing required entry {required}")
        listed = sorted(pkg["file"] for pkg in parsed_bundle["packages"])
        if listed != ["nexora-app-welcome-1.1.nxp", "nexora-hello-1.1.nxp"]:
            failure_reasons.append(f"unexpected embedded packages: {listed}")

        # Tampered bundle must fail signature verification.
        tampered_bundle = bytearray(bundle_blob)
        tampered_bundle[-1] ^= 0x01
        tampered_bundle_rejected = False
        try:
            parse_update(bytes(tampered_bundle), PUB_PEM)
        except ValueError:
            tampered_bundle_rejected = True
        if not tampered_bundle_rejected:
            failure_reasons.append("tampered update bundle was not rejected")
        tracked_tampered = ARTIFACT_DIR / "updates" / "nexora-update-1.1-tampered.nxu"
        if tracked_tampered.is_file():
            try:
                parse_update(tracked_tampered.read_bytes(), PUB_PEM)
                failure_reasons.append("tracked tampered bundle was not rejected")
            except ValueError:
                pass

        # Tampered package fixture must fail package verification.
        tracked_tampered_pkg = ARTIFACT_DIR / "updates" / "nexora-hello-1.0-tampered.nxp"
        tampered_pkg_rejected = False
        if tracked_tampered_pkg.is_file():
            try:
                parse_and_verify(tracked_tampered_pkg.read_bytes(), PUB_PEM)
            except ValueError:
                tampered_pkg_rejected = True
            if not tampered_pkg_rejected:
                failure_reasons.append("tampered package fixture was not rejected")
        else:
            failure_reasons.append(f"tracked tampered package missing: {tracked_tampered_pkg}")

        # Signature must not verify under an unrelated Ed25519 key.
        wrong_key = temp / "wrong.key"
        wrong_pub = temp / "wrong.pub.pem"
        run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", str(wrong_key)],
            "generate wrong key")
        run(["openssl", "pkey", "-in", str(wrong_key), "-pubout", "-out", str(wrong_pub)],
            "derive wrong public key")
        wrong_key_rejected = not verify_ed25519(
            wrong_pub, bundle_blob[SIG_LEN:], bundle_blob[:SIG_LEN]
        )
        if not wrong_key_rejected:
            failure_reasons.append("bundle signature verified under a wrong public key")

        summary = {
            "test": "NEXORA OS M4 signed deterministic update bundle (NXUPD1)",
            "passed": not failure_reasons,
            "format": "NXUPD1",
            "version": parsed_bundle["version"],
            "package_count": parsed_bundle["package_count"],
            "packages": [
                {
                    "file": pkg["file"],
                    "name": pkg["package"]["name"],
                    "version": pkg["package"]["version"],
                    "bytes": pkg["package"]["bytes"],
                    "payload_digest_blake2b_256": pkg["package"]["digest"],
                }
                for pkg in parsed_bundle["packages"]
            ],
            "bundle_bytes": len(bundle_blob),
            "bundle_sha256": parsed_bundle["sha256"],
            "app_1_0_sha256": hashlib.sha256(a["app10"].read_bytes()).hexdigest(),
            "deterministic_rebuild": all(
                a[key].read_bytes() == b[key].read_bytes()
                for key in ("app10", "app11", "hello11", "bundle")
            ),
            "bundle_signature_verified": True,
            "embedded_package_signatures_verified": True,
            "tampered_bundle_rejected": tampered_bundle_rejected,
            "tampered_package_rejected": tampered_pkg_rejected,
            "wrong_key_rejected": wrong_key_rejected,
            "failure_reasons": failure_reasons,
        }
        result_dir = ARTIFACT_DIR / "artifacts"
        result_dir.mkdir(parents=True, exist_ok=True)
        (result_dir / "m4-update-test.json").write_text(
            json.dumps(summary, indent=2) + "\n", encoding="utf-8"
        )
        if failure_reasons:
            for reason in failure_reasons:
                log(f"FAIL: {reason}")
            return 1
        log(
            f"PASS: NXUPD1 {len(bundle_blob)} bytes, version 1.1, 2 signed embedded "
            "packages, byte-identical rebuilds, tamper/wrong-key rejected"
        )
        log(f"Result: {result_dir / 'm4-update-test.json'}")
        return 0
    finally:
        subprocess.run(["rm", "-rf", str(temp)], check=False)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        log(f"FAIL: {exc}")
        sys.exit(1)

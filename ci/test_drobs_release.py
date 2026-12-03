#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# ///
"""DROBS releases feed only DROBS's own updater, signed with DROBS's key.

    uv run --script ci/test_drobs_release.py
    uv run --with "cryptography>=50.0.2,<51" ci/test_drobs_release.py

The CI self-tests run on plain Python (ci/test_ci_tests_stdlib_only.py), so
the tests that sign or load keys skip unless the cryptography package is
installed; the second command runs them too.

Checks ci/drobs_release.py (the release job's version gate and update
manifest) against what frontend/utility/AutoUpdateThread.cpp.hpp accepts, and
that the Windows build points the updater at DROBS's releases and key, and
only release builds check for updates.
"""

from __future__ import annotations

import hashlib
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("drobs_release", ROOT / "ci" / "drobs_release.py")
drobs_release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drobs_release)

HAS_CRYPTOGRAPHY = importlib.util.find_spec("cryptography") is not None
needs_cryptography = unittest.skipUnless(HAS_CRYPTOGRAPHY, "needs the cryptography package")


def primitives(name: str):
    """cryptography.hazmat.primitives.<name>, imported only by the tests that need it."""

    return importlib.import_module(f"cryptography.hazmat.primitives.{name}")

PUBLIC_KEY = ROOT / "frontend" / "data" / "DROBSPublicRSAKey.pem"


def new_key():
    serialization, rsa = primitives("serialization"), primitives("asymmetric.rsa")

    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    pem = key.private_bytes(
        serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()
    )
    return key, pem


class VersionTest(unittest.TestCase):
    def test_order_matches_the_updater(self):
        ordered = ["0.9.9", "1.0.0-beta.2", "1.0.0-beta.10", "1.0.0-rc.1", "1.0.0", "1.0.1", "1.10.0"]
        for older, newer in zip(ordered, ordered[1:]):
            self.assertLess(drobs_release.compare_versions(older, newer), 0, (older, newer))
            self.assertGreater(drobs_release.compare_versions(newer, older), 0, (older, newer))
        self.assertEqual(drobs_release.compare_versions("1.2.3", "1.2.3"), 0)

    def test_new_version_must_be_newer_than_every_release(self):
        tags = ["refs/tags/drobs-v1.0.0", "refs/tags/drobs-v1.1.0^{}", "obs-studio-rust-v9.9.9", "v40.0.0"]
        drobs_release.check_version("1.1.1", tags)
        drobs_release.check_version("2.0.0-beta.1", tags)
        for stale in ("1.1.0", "1.0.5", "1.1.0-beta.1"):
            with self.assertRaises(drobs_release.ReleaseError, msg=stale):
                drobs_release.check_version(stale, tags)

    def test_cli_accepts_an_empty_tag_list(self):
        # The first release: the repository has no tags, so the list is empty.
        with tempfile.TemporaryDirectory() as tmp:
            tags = Path(tmp) / "tags.txt"
            tags.write_text("", encoding="utf-8")
            self.assertEqual(drobs_release.main(["check-version", "--version", "1.0.0", "--tags", str(tags)]), 0)
            self.assertEqual(
                drobs_release.main(["check-version", "--version", "1.0.0", "--tags", str(Path(tmp) / "missing.txt")]), 1
            )

    def test_workflow_writes_the_tag_file_even_when_empty(self):
        workflow = (ROOT / ".github" / "workflows" / "drobs-windows.yaml").read_text()
        self.assertIn('[IO.File]::WriteAllLines("$env:RUNNER_TEMP/tags.txt"', workflow)
        self.assertNotIn("| Set-Content -Path \"$env:RUNNER_TEMP/tags.txt\"", workflow)

    def test_rejects_malformed_versions(self):
        for bad in ("1.0", "v1.0.0", "1.0.0-", "1.0.0-beta..1", "1.0.0 ", "01.0"):
            with self.assertRaises(drobs_release.ReleaseError, msg=bad):
                drobs_release.check_version(bad, [])


class FeedTest(unittest.TestCase):
    @needs_cryptography
    def test_signed_manifest_matches_updater_rules(self):
        hashes, padding = primitives("hashes"), primitives("asymmetric.padding")

        key, pem = new_key()
        with tempfile.TemporaryDirectory() as tmp:
            zip_path = Path(tmp) / "DROBS-1.2.0-windows-x64.zip"
            zip_path.write_bytes(b"PK\x03\x04 not really a zip")
            written = drobs_release.write_feed("1.2.0", zip_path, Path(tmp) / "feed", pem, "Faster startup")
            self.assertEqual([p.name for p in written], ["manifest.json", "manifest.json.sig"])
            body = written[0].read_bytes()
            signature = bytes.fromhex(written[1].read_text().strip())
            key.public_key().verify(signature, body, padding.PKCS1v15(), hashes.SHA512())

            data = json.loads(body)
            entry = data["windows"]["x64"]
            # The checks ParseObsRustManifest makes, with DROBS's tag prefix.
            self.assertEqual(data["version"], "1.2.0")
            self.assertEqual(data["tag"], "drobs-v1.2.0")
            self.assertEqual(data["notes"], "Faster startup")
            self.assertEqual(
                entry["url"],
                "https://github.com/indicouchcoding/dro-bs/releases/download/drobs-v1.2.0/" + entry["name"],
            )
            self.assertEqual(entry["sha256"], hashlib.sha256(zip_path.read_bytes()).hexdigest())
            self.assertEqual(entry["size"], zip_path.stat().st_size)

    def test_no_key_means_no_feed(self):
        with tempfile.TemporaryDirectory() as tmp:
            zip_path = Path(tmp) / "DROBS-1.2.0-windows-x64.zip"
            zip_path.write_bytes(b"zip")
            self.assertEqual(drobs_release.write_feed("1.2.0", zip_path, Path(tmp) / "feed", None, ""), [])
            self.assertFalse((Path(tmp) / "feed" / "manifest.json").exists())


class BuildWiringTest(unittest.TestCase):
    @needs_cryptography
    def test_public_key_is_rsa_4096(self):
        serialization, rsa = primitives("serialization"), primitives("asymmetric.rsa")

        key = serialization.load_pem_public_key(PUBLIC_KEY.read_bytes())
        self.assertIsInstance(key, rsa.RSAPublicKey)
        self.assertEqual(key.key_size, 4096)

    def test_windows_build_points_at_drobs(self):
        cmake = (ROOT / "frontend" / "cmake" / "os-windows.cmake").read_text()
        for define in (
            'WIN_UPDATE_FEED_URL="https://github.com/indicouchcoding/dro-bs/releases/latest/download/"',
            f'WIN_RELEASE_DOWNLOAD_URL="{drobs_release.DOWNLOAD_URL}"',
            f'WIN_RELEASE_TAG_PREFIX="{drobs_release.TAG_PREFIX}"',
            f'UPDATE_PUBLIC_KEY_FILE="{PUBLIC_KEY.name}"',
        ):
            self.assertIn(define, cmake)
        self.assertIn('"$ENV{DROBS_UPDATES}" STREQUAL "1"', cmake)

    def test_only_release_builds_check_for_updates(self):
        app = (ROOT / "frontend" / "OBSApp.cpp.hpp").read_text()
        body = app[app.index("bool OBSApp::IsUpdaterDisabled()") :]
        body = body[: body.index("\n}\n")]
        self.assertIn("#ifdef DROBS_UPDATES", body)
        self.assertIn("return opt_disable_updater;", body)
        self.assertIn("#else\n\treturn true;", body)

    def test_updater_uses_the_tag_prefix(self):
        source = (ROOT / "frontend" / "utility" / "AutoUpdateThread.cpp.hpp").read_text()
        self.assertIn("out.tag != WIN_RELEASE_TAG_PREFIX + out.version", source)
        self.assertNotIn('"obs-studio-rust-v" + out.version', source)

    def test_release_job_builds_with_updates_on(self):
        workflow = (ROOT / ".github" / "workflows" / "drobs-windows.yaml").read_text()
        self.assertIn("DROBS_UPDATES:", workflow)
        self.assertIn("OBS_RUST_VERSION:", workflow)
        self.assertIn("ci/drobs_release.py check-version", workflow)
        self.assertIn("ci/drobs_release.py feed", workflow)
        self.assertIn("DROBS_UPDATE_RSA_PRIVATE_KEY", workflow)

    def test_uv_is_installed_before_the_version_check(self):
        workflow = (ROOT / ".github" / "workflows" / "drobs-windows.yaml").read_text()
        build = workflow[workflow.index("  windows-x64:") : workflow.index("  release:")]
        check = build.index("ci/drobs_release.py check-version")
        self.assertIn("astral-sh/setup-uv@", build[:check])


if __name__ == "__main__":
    sys.exit(unittest.main())

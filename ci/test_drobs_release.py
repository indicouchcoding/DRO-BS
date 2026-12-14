#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# ///
"""DROBS releases feed only DROBS's own updater, signed with DROBS's key.

    uv run --script ci/test_drobs_release.py

Checks ci/drobs_release.py (the release job's version gate and update
manifest) against what frontend/utility/AutoUpdateThread.cpp.hpp accepts, and
that the Windows build points the updater at DROBS's releases and key, and
only release builds check for updates.
"""

from __future__ import annotations

import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("drobs_release", ROOT / "ci" / "drobs_release.py")
drobs_release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drobs_release)

PUBLIC_KEY = ROOT / "frontend" / "data" / "DROBSPublicRSAKey.pem"


def openssl(*args: str, data: bytes | None = None) -> bytes:
    return subprocess.run(["openssl", *args], input=data, capture_output=True, check=True).stdout


def new_key(tmp: Path) -> tuple[Path, bytes]:
    """A throwaway 2048-bit RSA key: (public key file, private key PEM)."""
    private = Path(tmp) / "test-key.pem"
    openssl("genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048", "-out", str(private))
    public = Path(tmp) / "test-key.pub.pem"
    openssl("pkey", "-in", str(private), "-pubout", "-out", str(public))
    return public, private.read_bytes()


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

    def test_rejects_malformed_versions(self):
        for bad in ("1.0", "v1.0.0", "1.0.0-", "1.0.0-beta..1", "1.0.0 ", "01.0"):
            with self.assertRaises(drobs_release.ReleaseError, msg=bad):
                drobs_release.check_version(bad, [])


class FeedTest(unittest.TestCase):
    def test_signed_manifest_matches_updater_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            public, pem = new_key(tmp)
            zip_path = Path(tmp) / "DROBS-1.2.0-windows-x64.zip"
            zip_path.write_bytes(b"PK\x03\x04 not really a zip")
            written = drobs_release.write_feed("1.2.0", zip_path, Path(tmp) / "feed", pem, "Faster startup")
            self.assertEqual([p.name for p in written], ["manifest.json", "manifest.json.sig"])
            body = written[0].read_bytes()
            signature = bytes.fromhex(written[1].read_text().strip())
            sig_file = Path(tmp) / "manifest.sig.bin"
            sig_file.write_bytes(signature)
            # PKCS#1 v1.5 SHA-512, what FetchAndVerifyFile checks; raises if it does not verify.
            openssl("dgst", "-sha512", "-verify", str(public), "-signature", str(sig_file), data=body)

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
    def test_public_key_is_rsa_4096(self):
        text = openssl("pkey", "-pubin", "-in", str(PUBLIC_KEY), "-text", "-noout").decode()
        self.assertRegex(text, r"Public-Key: \(4096 bit\)")
        self.assertIn("Exponent:", text, "not an RSA key")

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

    def test_update_keeps_a_left_out_browser_source_out(self):
        # The installer lets a user leave the browser source out; the update
        # copies the whole release ZIP, so it must drop the browser source
        # when the install has none, before copying.
        source = (ROOT / "frontend" / "utility" / "AutoUpdateThread.cpp.hpp").read_text()
        guard = source.index("core\\\\obs-browser")
        self.assertLess(source.index("Expand-Archive"), guard)
        self.assertLess(guard, source.index("robocopy $tmp $dest"))
        line = source[source.rfind("\n", 0, guard) : source.index("\n", guard)]
        self.assertIn("Test-Path", line)
        self.assertIn("$dest", line)

    def test_release_job_builds_with_updates_on(self):
        workflow = (ROOT / ".github" / "workflows" / "drobs-windows.yaml").read_text()
        self.assertIn("DROBS_UPDATES:", workflow)
        self.assertIn("OBS_RUST_VERSION:", workflow)
        self.assertIn("ci/drobs_release.py check-version", workflow)
        self.assertIn("ci/drobs_release.py feed", workflow)
        self.assertIn("DROBS_UPDATE_RSA_PRIVATE_KEY", workflow)


if __name__ == "__main__":
    sys.exit(unittest.main())

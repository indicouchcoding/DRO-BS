#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# ///
"""Publish-side helpers for a DROBS release (drobs-windows.yaml's release job).

    uv run --script ci/drobs_release.py check-version --version 1.1.0 --tags tags.txt
    uv run --script ci/drobs_release.py feed --version 1.1.0 --zip DROBS-1.1.0-windows-x64.zip \\
        --out feed [--rsa-key key.pem] [--notes "..."]

check-version: the version is <MAJOR>.<MINOR>.<PATCH>[-<pre>] (what CMake's
OBS_RUST_VERSION accepts) and newer than every drobs-v* tag listed in
--tags (one tag per line, as `git ls-remote --tags` or the releases API give
them). A release can never go backwards or reuse a version.

feed: writes manifest.json, the file DROBS's Windows updater
(frontend/utility/AutoUpdateThread.cpp.hpp) reads from
https://github.com/indicouchcoding/dro-bs/releases/latest/download/. It names
the release's ZIP with its SHA-256 and size; the updater downloads it, checks
both, and copies it over the install. With --rsa-key it also writes
manifest.json.sig: a hex RSA PKCS#1 v1.5 SHA-512 signature that
FetchAndVerifyFile checks against frontend/data/DROBSPublicRSAKey.pem. Without
a key no manifest is written at all: an unsigned manifest would be rejected by
every installed copy, so the release simply ships without an update feed.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = "https://github.com/indicouchcoding/dro-bs"
DOWNLOAD_URL = f"{REPO}/releases/download/"
TAG_PREFIX = "drobs-v"
VERSION_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*))?$")


class ReleaseError(Exception):
    pass


def parse_version(text: str) -> tuple:
    match = VERSION_RE.match(text)
    if not match:
        raise ReleaseError(f"{text!r} is not a version like 1.2.3 or 1.2.3-beta.1")
    core = tuple(int(part) for part in match.group(1, 2, 3))
    pre = match.group(4).split(".") if match.group(4) else []
    return core, pre


def compare_versions(a: str, b: str) -> int:
    """SemVer precedence, as obs-rust-update.hpp's CompareObsRustVersions."""

    (core_a, pre_a), (core_b, pre_b) = parse_version(a), parse_version(b)
    if core_a != core_b:
        return -1 if core_a < core_b else 1
    if not pre_a or not pre_b:
        return (not pre_a) - (not pre_b)
    for x, y in zip(pre_a, pre_b):
        if x == y:
            continue
        if x.isdigit() and y.isdigit():
            return -1 if int(x) < int(y) else 1
        if x.isdigit() != y.isdigit():
            return -1 if x.isdigit() else 1
        return -1 if x < y else 1
    return (len(pre_a) > len(pre_b)) - (len(pre_a) < len(pre_b))


def released_versions(tags: list[str]) -> list[str]:
    found = []
    for line in tags:
        tag = line.strip().rsplit("/", 1)[-1].removesuffix("^{}")
        if tag.startswith(TAG_PREFIX):
            version = tag[len(TAG_PREFIX) :]
            if VERSION_RE.match(version):
                found.append(version)
    return found


def check_version(version: str, tags: list[str]) -> None:
    parse_version(version)
    for released in released_versions(tags):
        if compare_versions(version, released) <= 0:
            raise ReleaseError(
                f"DROBS {released} is already released; pick a version newer than it (not {version})"
            )


def sign(key_pem: bytes, data: bytes) -> str:
    """Hex RSA PKCS#1 v1.5 SHA-512 signature of data, made with the openssl CLI
    (on every runner) so neither this script nor its tests need a Python
    crypto package."""
    with tempfile.TemporaryDirectory() as tmp:
        key = Path(tmp) / "key.pem"
        key.touch(mode=0o600)
        key.write_bytes(key_pem)
        result = subprocess.run(
            ["openssl", "dgst", "-sha512", "-sign", str(key)], input=data, capture_output=True, check=False
        )
    if result.returncode != 0:
        raise ReleaseError("openssl could not sign the manifest: " + result.stderr.decode(errors="replace").strip())
    return result.stdout.hex()


def manifest(version: str, zip_path: Path, notes: str) -> dict:
    parse_version(version)
    name = zip_path.name
    if "/" in name or "\\" in name or not name.endswith(".zip"):
        raise ReleaseError(f"{name!r} is not a ZIP file name")
    data = zip_path.read_bytes()
    if not data:
        raise ReleaseError(f"{name} is empty")
    tag = TAG_PREFIX + version
    return {
        "version": version,
        "tag": tag,
        "notes": notes,
        "windows": {
            "x64": {
                "name": name,
                "url": f"{DOWNLOAD_URL}{tag}/{name}",
                "sha256": hashlib.sha256(data).hexdigest(),
                "size": len(data),
            }
        },
    }


def write_feed(version: str, zip_path: Path, out: Path, key_pem: bytes | None, notes: str) -> list[Path]:
    if not key_pem:
        return []
    out.mkdir(parents=True, exist_ok=True)
    body = (json.dumps(manifest(version, zip_path, notes), indent=2) + "\n").encode()
    written = [out / "manifest.json", out / "manifest.json.sig"]
    written[0].write_bytes(body)
    written[1].write_text(sign(key_pem, body) + "\n", encoding="ascii")
    return written


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    c = sub.add_parser("check-version")
    c.add_argument("--version", required=True)
    c.add_argument("--tags", type=Path, help="file with one existing tag per line")
    f = sub.add_parser("feed")
    f.add_argument("--version", required=True)
    f.add_argument("--zip", required=True, type=Path)
    f.add_argument("--out", required=True, type=Path)
    f.add_argument("--rsa-key", type=Path)
    f.add_argument("--notes", default="")
    args = parser.parse_args(argv)
    try:
        if args.command == "check-version":
            if args.tags and not args.tags.is_file():
                raise ReleaseError(f"{args.tags} does not exist; list the tags first (an empty file means none)")
            tags = args.tags.read_text(encoding="utf-8").splitlines() if args.tags else []
            check_version(args.version, tags)
            print(f"DROBS {args.version} is a new version")
        else:
            key = args.rsa_key.read_bytes() if args.rsa_key and args.rsa_key.is_file() else None
            key = key if key and key.strip() else None
            written = write_feed(args.version, args.zip, args.out, key, args.notes)
            if not written:
                print("::warning::DROBS_UPDATE_RSA_PRIVATE_KEY is not set; this release has no update feed")
            for path in written:
                print(path)
    except ReleaseError as error:
        print(f"::error::{error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

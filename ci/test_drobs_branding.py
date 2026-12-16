#!/usr/bin/env -S uv run --script
"""DROBS looks and reads like DROBS, not like OBS with a new icon.

Usage:
    uv run python -m unittest ci/test_drobs_branding.py

Checks the parts a user sees: the default theme, the English UI text, the
Windows executable's details, the MSI installer art and the tray icons.
"OBS" stays where it means the original OBS Studio or the OBS Project.
"""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DROBS_THEME_ID = "io.github.indicouchcoding.DROBS"
# English strings whose "OBS" means OBS Studio itself, the OBS Project, a
# fixed device name, or Linux-only desktop hotkey help.
OBS_MEANS_UPSTREAM = {
    "About.Contribute",
    "About.Info",
    "Basic.DeviceBusy.OtherOBS",
    "Basic.VCam.Audio",
    "Basic.VCam.AudioUnavailable",
    "CrashHandling.Labels.PrivacyNotice",
    "EncoderMissing.NVENC.Unsupported.Kepler",
    "Importer.HelpText",
    "OBSClassic",
    "Wine.Text",
}
LINUX_HOTKEY_PREFIXES = (
    "Basic.Settings.Hotkeys.Background.",
    "Basic.StatusBar.Hotkeys",
)
OBS_WORD = re.compile(r"(?<![A-Za-z0-9_])OBS(?![A-Za-z0-9_])")


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


# The owner's spelling of the app's name everywhere a user reads it.
NAME = "DRO-BS"
BARE_DROBS = re.compile(r"(?<![A-Za-z0-9_.-])DROBS(?![A-Za-z0-9_])")


class DrobsBranding(unittest.TestCase):
    def test_user_facing_name_is_dro_bs(self) -> None:
        values = [
            m.group(2)
            for m in re.finditer(
                r'^([A-Za-z0-9_.]+)="(.*)"$',
                text("frontend/data/locale/en-US.ini"),
                re.M,
            )
        ]
        self.assertEqual(
            [v for v in values if BARE_DROBS.search(v)],
            [],
            "UI text spells the name DROBS",
        )
        self.assertIn(
            f'"{NAME} %s (based on OBS %s)"', text("frontend/utility/product-name.c.h")
        )
        self.assertIn(
            f'set(OBS_RC_PRODUCT_NAME "{NAME}")',
            text("frontend/cmake/os-windows.cmake"),
        )
        self.assertIn(
            f'VALUE "CompanyName", "{NAME}"', text("frontend/cmake/windows/obs.rc.in")
        )
        cpack = text("cmake/windows/cpackconfig.cmake")
        self.assertIn(f'set(CPACK_WIX_PROGRAM_MENU_FOLDER "{NAME}")', cpack)
        self.assertIn(f'set(CPACK_PACKAGE_EXECUTABLES obs64 "{NAME}")', cpack)
        self.assertIn(
            f'set(CPACK_PACKAGE_NAME "{NAME}")',
            text("cmake/windows/cpack-wix-generator.cmake"),
        )
        self.assertIn(f"name: '{NAME}';", text("frontend/data/themes/Yami_DROBS.ovt"))
        self.assertIn(
            f'--title "{NAME} $VERSION"', text(".github/workflows/drobs-windows.yaml")
        )

    def test_drobs_theme_is_the_default(self) -> None:
        theme = text("frontend/data/themes/Yami_DROBS.ovt")
        self.assertIn(f"id: '{DROBS_THEME_ID}';", theme)
        self.assertIn("extends: 'com.obsproject.Yami';", theme)
        self.assertIn(
            f'#define DEFAULT_THEME "{DROBS_THEME_ID}"',
            text("frontend/cmake/templates/ui-config.h.in"),
        )

    def test_drobs_theme_only_sets_colors(self) -> None:
        # Extra style rules cost draw time on old PCs; colors cost nothing.
        theme = text("frontend/data/themes/Yami_DROBS.ovt")
        body = re.sub(r"/\*.*?\*/", "", theme, flags=re.S)
        body = re.sub(r"@OBSThemeMeta\s*\{.*?\}", "", body, flags=re.S)
        body = re.sub(r"@OBSThemeVars\s*\{.*?\}", "", body, flags=re.S)
        self.assertEqual(
            body.strip(), "", "the DROBS theme should only set Yami's variables"
        )

    def test_english_ui_says_drobs(self) -> None:
        leftovers = []
        for line in text("frontend/data/locale/en-US.ini").splitlines():
            match = re.match(r'^([A-Za-z0-9_.]+)="(.*)"$', line)
            if not match:
                continue
            key, value = match.groups()
            if key in OBS_MEANS_UPSTREAM or key.startswith(LINUX_HOTKEY_PREFIXES):
                continue
            if OBS_WORD.search(value.replace("\\n", "\n")):
                leftovers.append(key)
        self.assertEqual(leftovers, [], "these strings still call the app OBS")

    def test_windows_exe_details_say_drobs(self) -> None:
        self.assertIn(
            'VALUE "CompanyName", "DRO-BS"', text("frontend/cmake/windows/obs.rc.in")
        )

    def test_installer_uses_drobs_art(self) -> None:
        cpack = text("cmake/windows/cpackconfig.cmake")
        for name, size in (("banner", (493, 58)), ("dialog", (493, 312))):
            rel = f"frontend/cmake/windows/drobs-wix-{name}.bmp"
            self.assertIn("${CMAKE_SOURCE_DIR}/" + rel, cpack)
            data = (ROOT / rel).read_bytes()
            self.assertEqual(data[:2], b"BM")
            width = int.from_bytes(data[18:22], "little", signed=True)
            height = abs(int.from_bytes(data[22:26], "little", signed=True))
            self.assertEqual((width, height), size, rel)

    def test_drobs_theme_is_the_scene_deck_look(self) -> None:
        # The "Scene Deck" design: graphite panels on a near-black window,
        # the emblem's orange, off-white text, rounder corners.
        theme = text("frontend/data/themes/Yami_DROBS.ovt")
        for line in (
            "--grey7: #0D0E11;",
            "--grey6: #15171C;",
            "--grey5: #1D2027;",
            "--orange2: #FF6B1A;",
            "--text: #ECEDEF;",
            "--text_muted: #9AA0AA;",
            "--border_radius: 8px;",
        ):
            self.assertIn(line, theme)

    def test_menu_bar_shows_drobs_branding(self) -> None:
        # The emblem and wordmark sit left of File (the menus themselves stay
        # OBS's). Nothing right of Help: the status bar already shows CPU,
        # GPU, dropped frames and fps.
        qrc = text("frontend/forms/obs.qrc")
        for image in ("images/drobs-emblem.png", "images/drobs-wordmark.png"):
            self.assertIn(f"<file>{image}</file>", qrc)
            self.assertTrue((ROOT / "frontend/forms" / image).is_file(), image)
        branding = text("frontend/widgets/OBSBasic_Branding.cpp.hpp")
        self.assertIn("Qt::TopLeftCorner", branding)
        self.assertNotIn("Qt::TopRightCorner", branding)
        self.assertNotIn("UpdateDrobsHealth", text("frontend/widgets/OBSBasic.hpp"))
        self.assertIn(":/res/images/drobs-wordmark.png", branding)
        self.assertIn("InitDrobsBranding();", text("frontend/widgets/OBSBasic.cpp.hpp"))
        self.assertIn(
            '#include "frontend/widgets/OBSBasic_Branding.cpp.hpp"',
            text("frontend/build/frontend.widgets-2+.hpp.cpp"),
        )

    def test_tray_icons_match_app_icon(self) -> None:
        # The tray icons are the app icon plus a pause or record badge, so
        # their top third (no badge there) matches the app icon's.
        app = (ROOT / "frontend/forms/images/obs.png").read_bytes()
        for name in ("obs_paused.png", "tray_active.png"):
            icon = (ROOT / "frontend/forms/images" / name).read_bytes()
            self.assertNotEqual(icon, app)
            self.assertEqual(top_half_pixels(name), top_half_pixels("obs.png"), name)


def png_chunks(data: bytes):
    pos = 8
    while pos < len(data):
        length = int.from_bytes(data[pos : pos + 4], "big")
        yield data[pos + 4 : pos + 8], data[pos + 8 : pos + 8 + length]
        pos += 12 + length


def paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def unfilter(kind: int, line: bytearray, prev: bytearray) -> bytearray:
    for i in range(len(line)):
        a = line[i - 4] if i >= 4 else 0
        b = prev[i]
        c = prev[i - 4] if i >= 4 else 0
        pred = {0: 0, 1: a, 2: b, 3: (a + b) // 2, 4: paeth(a, b, c)}[kind]
        line[i] = (line[i] + pred) & 0xFF
    return line


def top_half_pixels(name: str) -> bytes:
    """The top third of an 8-bit RGBA PNG's rows, decoded."""
    import zlib

    chunks = list(png_chunks((ROOT / "frontend/forms/images" / name).read_bytes()))
    header = next(body for kind, body in chunks if kind == b"IHDR")
    width, height = (
        int.from_bytes(header[0:4], "big"),
        int.from_bytes(header[4:8], "big"),
    )
    if (header[8], header[9]) != (8, 6):
        raise AssertionError(f"{name}: expected 8-bit RGBA PNG")
    raw = zlib.decompress(b"".join(body for kind, body in chunks if kind == b"IDAT"))
    stride = width * 4
    rows, prev = [], bytearray(stride)
    for y in range(height // 3):
        start = y * (stride + 1)
        prev = unfilter(
            raw[start], bytearray(raw[start + 1 : start + 1 + stride]), prev
        )
        rows.append(bytes(prev))
    return b"".join(rows)


if __name__ == "__main__":
    unittest.main()

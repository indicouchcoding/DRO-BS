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
    "Basic.DeviceBusy.OtherOBS",
    "Basic.VCam.Audio",
    "Basic.VCam.AudioUnavailable",
    "CrashHandling.Labels.PrivacyNotice",
    "EncoderMissing.NVENC.Unsupported.Kepler",
    "Importer.HelpText",
    "OBSClassic",
    "Wine.Text",
}
LINUX_HOTKEY_PREFIXES = ("Basic.Settings.Hotkeys.Background.", "Basic.StatusBar.Hotkeys")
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
            for m in re.finditer(r'^([A-Za-z0-9_.]+)="(.*)"$', text("frontend/data/locale/en-US.ini"), re.M)
        ]
        self.assertEqual([v for v in values if BARE_DROBS.search(v)], [], "UI text spells the name DROBS")
        self.assertIn(f'"{NAME} %s (based on OBS %s)"', text("frontend/utility/product-name.c.h"))
        self.assertIn(f'set(OBS_RC_PRODUCT_NAME "{NAME}")', text("frontend/cmake/os-windows.cmake"))
        self.assertIn(f'VALUE "CompanyName", "{NAME}"', text("frontend/cmake/windows/obs.rc.in"))
        cpack = text("cmake/windows/cpackconfig.cmake")
        self.assertIn(f'set(CPACK_WIX_PROGRAM_MENU_FOLDER "{NAME}")', cpack)
        self.assertIn(f'set(CPACK_PACKAGE_EXECUTABLES obs64 "{NAME}")', cpack)
        self.assertIn(f'set(CPACK_PACKAGE_NAME "{NAME}")', text("cmake/windows/cpack-wix-generator.cmake"))
        self.assertIn(f"name: '{NAME}';", text("frontend/data/themes/Yami_DROBS.ovt"))
        self.assertIn(f'--title "{NAME} $VERSION"', text(".github/workflows/drobs-windows.yaml"))

    def test_drobs_theme_is_the_default(self) -> None:
        theme = text("frontend/data/themes/Yami_DROBS.ovt")
        self.assertIn(f"id: '{DROBS_THEME_ID}';", theme)
        self.assertIn("extends: 'com.obsproject.Yami';", theme)
        self.assertIn(f'#define DEFAULT_THEME "{DROBS_THEME_ID}"', text("frontend/cmake/templates/ui-config.h.in"))

    def test_drobs_theme_only_sets_colors(self) -> None:
        # Extra style rules cost draw time on old PCs; colors cost nothing.
        theme = text("frontend/data/themes/Yami_DROBS.ovt")
        body = re.sub(r"/\*.*?\*/", "", theme, flags=re.S)
        body = re.sub(r"@OBSThemeMeta\s*\{.*?\}", "", body, flags=re.S)
        body = re.sub(r"@OBSThemeVars\s*\{.*?\}", "", body, flags=re.S)
        self.assertEqual(body.strip(), "", "the DROBS theme should only set Yami's variables")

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
        self.assertIn('VALUE "CompanyName", "DRO-BS"', text("frontend/cmake/windows/obs.rc.in"))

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

    def test_tray_icons_match_app_icon(self) -> None:
        # The tray icons are the app icon plus a pause or record badge, so
        # their top third (no badge there) matches the app icon's.
        app = (ROOT / "frontend/forms/images/obs.png").read_bytes()
        for name in ("obs_paused.png", "tray_active.png"):
            icon = (ROOT / "frontend/forms/images" / name).read_bytes()
            self.assertNotEqual(icon, app)
            self.assertEqual(top_half_pixels(name), top_half_pixels("obs.png"), name)


def top_half_pixels(name: str) -> bytes:
    import zlib

    data = (ROOT / "frontend/forms/images" / name).read_bytes()
    pos, idat, width, height = 8, b"", 0, 0
    color_type = bit_depth = 0
    while pos < len(data):
        length = int.from_bytes(data[pos : pos + 4], "big")
        kind = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        if kind == b"IHDR":
            width = int.from_bytes(chunk[0:4], "big")
            height = int.from_bytes(chunk[4:8], "big")
            bit_depth, color_type = chunk[8], chunk[9]
        elif kind == b"IDAT":
            idat += chunk
        pos += 12 + length
    if (bit_depth, color_type) != (8, 6):
        raise AssertionError(f"{name}: expected 8-bit RGBA PNG")
    raw = zlib.decompress(idat)
    stride = width * 4
    rows, prev = [], bytearray(stride)
    for y in range(height):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = prev[i]
            c = prev[i - 4] if i >= 4 else 0
            if f == 1:
                line[i] = (line[i] + a) & 0xFF
            elif f == 2:
                line[i] = (line[i] + b) & 0xFF
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 0xFF
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append(bytes(line))
        prev = line
    return b"".join(rows[: height // 3])


if __name__ == "__main__":
    unittest.main()

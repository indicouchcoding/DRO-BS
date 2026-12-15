#!/usr/bin/env -S uv run --script
"""Low-spec mode caps the browser sources' frame rate (DROBS).

uv run python -m unittest ci/test_low_spec_mode.py
"""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOW_SPEC = ROOT / "frontend/widgets/OBSBasic_LowSpec.cpp.hpp"
PROC = "obs_browser_set_frame_rate_cap"


def function(signature: str) -> str:
    text = LOW_SPEC.read_text()
    start = text.index(signature)
    return text[start : text.index("\n}\n", start)]


def apply_body() -> str:
    # ApplyLowSpecMode hands the cap to a helper (cognitive complexity, #5453).
    body = function("void OBSBasic::ApplyLowSpecMode(bool enable)")
    assert "SetBrowserFrameRateCap(enable);" in body
    return function("void SetBrowserFrameRateCap(bool enable)")


class LowSpecBrowserFrameRate(unittest.TestCase):
    def test_low_spec_mode_sets_and_clears_the_browser_cap(self):
        body = apply_body()
        self.assertIn(f'"{PROC}"', body)
        self.assertIn("obs_get_proc_handler()", body)
        # On: a cap; off: 0, which obs-browser reads as no cap.
        self.assertRegex(body, r'calldata_set_float\(&\w+, "fps", enable \? \w+ : 0\.0\)')
        self.assertIn("calldata_free(", body)

    def test_cap_is_below_a_60_fps_canvas(self):
        text = LOW_SPEC.read_text()
        match = re.search(r"kLowSpecBrowserFps = ([0-9.]+);", text)
        self.assertIsNotNone(match)
        self.assertEqual(float(match.group(1)), 30.0)

    def test_tooltip_mentions_browser_sources(self):
        locale = (ROOT / "frontend/data/locale/en-US.ini").read_text()
        tooltip = re.search(r'^DROBS\.LowSpec\.Tooltip="(.*)"$', locale, re.M).group(1)
        self.assertIn("browser sources", tooltip)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env -S uv run --script
"""Settings tabs other than General must initialize when clicked.

    uv run python -m unittest ci/test_settings_loading_flag.py

`OBSBasicSettings::loading` starts true, and on_listWidget_itemSelectionChanged
ignores every click while it is true. Since tabs load lazily (#6839) the
constructor only hydrates General, inside EnsurePageInitialized's guard that
restores the previous value, so nothing set `loading` back to false: every
other tab stayed uninitialized (empty Stream service list, defaults
everywhere). The constructor must clear it once General is loaded.
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SETTINGS = ROOT / "frontend/settings/OBSBasicSettings.cpp.hpp"


class LoadingFlag(unittest.TestCase):
    def constructor(self) -> str:
        source = SETTINGS.read_text()
        start = source.index("OBSBasicSettings::OBSBasicSettings(")
        return source[start : source.index("OBSBasicSettings::~OBSBasicSettings()", start)]

    def test_constructor_clears_loading_after_general(self):
        body = self.constructor()
        general = body.index("EnsurePageInitialized(Pages::GENERAL);")
        self.assertRegex(body[general:], r"\bloading = false;")

    def test_clicks_are_ignored_while_loading(self):
        # The reason the flag matters: the page-switch handler bails on it.
        source = SETTINGS.read_text()
        start = source.index("void OBSBasicSettings::on_listWidget_itemSelectionChanged()")
        handler = source[start : source.index("\n}\n", start)]
        self.assertTrue(re.search(r"if \(loading \|\|", handler))


if __name__ == "__main__":
    unittest.main()

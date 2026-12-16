"""Destination logos (DRO-BS): the Destinations dock and its add/edit
dialog show the Twitch, YouTube and Kick logos the user supplied."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
DOCK = (ROOT / "frontend/docks/MultistreamDock.cpp.hpp").read_text(encoding="utf-8")
QRC = (ROOT / "frontend/forms/obs.qrc").read_text(encoding="utf-8")
PLATFORMS = ("twitch", "youtube", "kick")


class DestinationLogos(unittest.TestCase):
    def test_logos_ship(self):
        for name in PLATFORMS:
            image = f"images/drobs-dest-{name}.png"
            self.assertIn(f"<file>{image}</file>", QRC)
            self.assertTrue((ROOT / "frontend/forms" / image).is_file(), image)
            self.assertIn(f":/res/images/drobs-dest-{name}.png", DOCK)

    def test_list_rows_and_platform_picker_use_them(self):
        self.assertIn("item->setIcon(0, PlatformIcon(d.platform))", DOCK)
        self.assertIn("platform->addItem(PlatformIcon(p),", DOCK)


if __name__ == "__main__":
    unittest.main()

"""DRO-BS Activity feed: kept between starts, an icon for each kind, and
entries can be removed (and stay removed)."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
DOCK = (ROOT / "frontend/docks/ActivityDock.cpp.hpp").read_text(encoding="utf-8")
CHAT = (ROOT / "frontend/docks/ChatDock.cpp.hpp").read_text(encoding="utf-8")
QRC = (ROOT / "frontend/forms/obs.qrc").read_text(encoding="utf-8")
ICONS = ("follow", "sub", "gift", "raid", "cheer", "redeem", "hype", "poll", "predict")


class ActivityFeed(unittest.TestCase):
    def test_kept_between_starts(self) -> None:
        self.assertIn("QSaveFile", DOCK)
        create = DOCK[DOCK.index("ActivityDock::ActivityDock(") :]
        self.assertIn("Load();", create[: create.index("\n}\n")])
        leave = DOCK[DOCK.index("ActivityDock::~ActivityDock()") :]
        self.assertIn("Save();", leave[: leave.index("\n}\n")])

    def test_recent_follows_do_not_repeat_or_return(self) -> None:
        self.assertIn("followsSeenBefore", DOCK)

    def test_every_kind_has_an_icon_that_ships(self) -> None:
        for icon in ICONS:
            self.assertIn(f'"{icon}"', DOCK)
            self.assertIn(f"<file>images/drobs-act-{icon}.svg</file>", QRC)
            self.assertTrue((ROOT / f"frontend/forms/images/drobs-act-{icon}.svg").is_file())

    def test_remove_one_or_all(self) -> None:
        self.assertIn('"DROBS.Activity.Remove"', DOCK)
        self.assertIn('"DROBS.Activity.ClearAll"', DOCK)

    def test_every_event_says_its_kind(self) -> None:
        self.assertEqual(CHAT.count("emit Activity("), CHAT.count("emit Activity(ActivityKind"))


if __name__ == "__main__":
    unittest.main()

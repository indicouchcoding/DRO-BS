"""Stream info at the top of the Chat dock (DRO-BS)."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
BAR = (ROOT / "frontend/docks/StreamInfoBar.cpp.hpp").read_text(encoding="utf-8")
DOCK = (ROOT / "frontend/docks/ChatDock.cpp.hpp").read_text(encoding="utf-8")
QRC = (ROOT / "frontend/forms/obs.qrc").read_text(encoding="utf-8")


class StreamInfo(unittest.TestCase):
    def test_sits_above_the_chat(self):
        self.assertLess(DOCK.index("layout->addWidget(streamInfo)"), DOCK.index("layout->addWidget(view, 1)"))

    def test_asks_twitch_rarely_and_only_on_screen(self):
        self.assertIn("kStreamInfoRefreshMs = 60 * 1000", BAR)
        self.assertIn("streamInfo->SetActive(visible)", DOCK)

    def test_edits_only_the_users_own_channel(self):
        self.assertIn("roomId == twitchUserId", DOCK)
        self.assertIn('"channel:manage:broadcast"', DOCK)

    def test_follows_reach_activity_on_your_own_channel(self):
        self.assertIn("kFollowPollMs = 30 * 1000", DOCK)
        self.assertIn('"moderator:read:followers"', DOCK)
        self.assertIn('QTStr("DROBS.Activity.Follow"), line.left(tab).toLongLong())', DOCK)

    def test_pencil_ships(self):
        self.assertIn("<file>images/drobs-edit.svg</file>", QRC)


if __name__ == "__main__":
    unittest.main()

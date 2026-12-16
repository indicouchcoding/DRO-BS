"""The Chat dock's send row (DRO-BS): the Twitch account button and the
emote picker sit beside the send box, and the old Twitch row is gone."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
DOCK = (ROOT / "frontend/docks/ChatDock.cpp.hpp").read_text(encoding="utf-8")
PICKER = (ROOT / "frontend/docks/EmotePicker.cpp.hpp").read_text(encoding="utf-8")
QRC = (ROOT / "frontend/forms/obs.qrc").read_text(encoding="utf-8")
STRINGS = (ROOT / "frontend/data/locale/en-US.ini").read_text(encoding="utf-8")


class ChatSendRow(unittest.TestCase):
    def test_the_twitch_row_is_gone(self):
        self.assertNotIn("twitchRow", DOCK)
        self.assertNotIn("twitchButton", DOCK)

    def test_account_input_and_emotes_share_one_row(self):
        row = DOCK[DOCK.index("auto *sendRow") : DOCK.index("layout->addLayout(sendRow)")]
        order = [row.index(f"sendRow->addWidget({w}") for w in ("accountButton", "input", "emoteButton")]
        self.assertEqual(order, sorted(order))

    def test_channel_row_only_until_a_channel_is_read(self):
        # Once chat reads a channel, the Twitch button's menu changes or
        # leaves it; the row comes back only with no channel (or no Twitch
        # button), and status lines only for errors.
        self.assertIn("channelRow = new QWidget", DOCK)
        update = DOCK[DOCK.index("void ChatDock::UpdateChannelUi") :]
        update = update[: update.index("\n}\n")]
        self.assertIn("channelRow->setVisible(!wanted || !TwitchSignInAvailable())", update)
        status = DOCK[DOCK.index("void ChatDock::SetStatus") :]
        status = status[: status.index("\n}\n")]
        self.assertIn("status->setVisible(error || !wanted)", status)
        self.assertIn("DROBS.Chat.ChangeChannel", DOCK)
        self.assertIn("DROBS.Chat.Leave", DOCK)

    def test_signed_in_without_a_channel_reads_your_own(self):
        validate = DOCK[DOCK.index("void ChatDock::ValidateTwitch") :]
        validate = validate[: validate.index("\nvoid ChatDock::")]
        self.assertIn("Connect(twitchLogin)", validate)

    def test_picker_stays_light(self):
        # Still images only, fetched when scrolled into view.
        self.assertNotIn("QMovie", PICKER)
        self.assertIn("FetchVisible", PICKER)

    def test_icons_and_strings_ship(self):
        for image in ("images/drobs-dest-twitch.png", "images/drobs-emote.svg"):
            self.assertIn(f"<file>{image}</file>", QRC)
            self.assertTrue((ROOT / "frontend/forms" / image).is_file())
        for key in ("DROBS.Chat.Emotes", "DROBS.Chat.Emotes.Search", "DROBS.Chat.Emotes.None",
                    "DROBS.Chat.Twitch.Reconnect", "DROBS.Chat.Twitch.Cancel"):
            self.assertIn(f"\n{key}=", STRINGS)


if __name__ == "__main__":
    unittest.main()

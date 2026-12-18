"""DRO-BS multichat: Kick chat beside Twitch's in the Chat dock (read-only,
Kick's public Pusher socket via frontend/docks/WebSocketClient), each line
marked with its site's logo while both are on; Kick subs, gifts and hosts
go to Activity."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8")


class KickChat(unittest.TestCase):
    def setUp(self):
        self.chat = text("frontend/docks/ChatDock.cpp.hpp")

    def test_kick_connects_over_pusher_and_answers_pings(self):
        self.assertIn("obs_chat_kick_url()", self.chat)
        self.assertIn("obs_chat_kick_subscribe(", self.chat)
        ping = self.chat.index("case OBS_CHAT_KICK_PING:")
        self.assertIn("obs_chat_kick_pong()", self.chat[ping : ping + 200])

    def test_kick_channel_lookup_and_saved_setting(self):
        self.assertIn('"https://kick.com/api/v2/channels/"', self.chat)
        self.assertIn("obs_chat_kick_chatroom_id(", self.chat)
        self.assertIn('"KickChannel"', self.chat)
        self.assertIn('"KickChatroom"', self.chat)

    def test_lines_carry_their_site(self):
        self.assertIn("QString platform;", text("frontend/docks/ChatDock.hpp"))
        self.assertIn("qrc:/res/images/drobs-dest-kick.png", self.chat)
        self.assertIn("qrc:/res/images/drobs-dest-twitch.png", self.chat)

    def test_kick_images_may_load(self):
        self.assertIn('host == "files.kick.com"', self.chat)

    def test_strings(self):
        ini = text("frontend/data/locale/en-US.ini")
        for key in ("Kick.Add", "Kick.Prompt", "Kick.Stop", "Kick.Connected", "Kick.LookupFailed"):
            self.assertIn(f"DROBS.Chat.{key}=", ini)
        self.assertIn("DROBS.Activity.OnKick=", ini)


if __name__ == "__main__":
    unittest.main()

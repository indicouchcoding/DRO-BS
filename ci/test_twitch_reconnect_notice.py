"""DRO-BS: a Twitch connection from before a permission was added keeps
working but misses features. The Chat dock says so on screen with a Reconnect
button, and a pencil the user can't use says why."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


class ReconnectNotice(unittest.TestCase):
    def setUp(self) -> None:
        self.chat = text("frontend/docks/ChatDock.cpp.hpp")

    def test_notice_covers_every_scope_the_sign_in_asks_for(self) -> None:
        scopes = self.chat[self.chat.index("kTwitchScopes =") :]
        scopes = scopes[: scopes.index(";")].replace('"\n', "").replace('"', "")
        self.assertIn("channel:read:redemptions", scopes)
        check = self.chat[self.chat.index("bool HasEveryTwitchScope(") :]
        check = check[: check.index("\n}\n")]
        # From the same list, so a new scope can't be forgotten.
        self.assertIn("kTwitchScopes", check)
        self.assertIn("obs_chat_auth_has_scope(", check)

    def test_notice_only_after_twitch_answered(self) -> None:
        update = self.chat[self.chat.index("void ChatDock::UpdateReconnectNotice()") :]
        update = update[: update.index("\n}\n")]
        self.assertIn("twitchChecked", update)
        self.assertIn("hasEveryScope", update)

    def test_pencil_says_why(self) -> None:
        bar = text("frontend/docks/StreamInfoBar.cpp.hpp")
        self.assertIn("editButton->setEnabled(", bar)
        ini = text("frontend/data/locale/en-US.ini")
        for key in (
            "DROBS.StreamInfo.Edit.NotYours",
            "DROBS.StreamInfo.Edit.Reconnect",
            "DROBS.Chat.Twitch.ReconnectNotice",
            "DROBS.Chat.Twitch.ReconnectButton",
        ):
            self.assertIn(f"{key}=", ini)


if __name__ == "__main__":
    unittest.main()

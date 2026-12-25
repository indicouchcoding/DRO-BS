"""DRO-BS chat tools: chat comes back after the internet drops, raids and
moderation work from the Chat dock, and categories show their box art."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


def body(src: str, name: str) -> str:
    start = src.index(name)
    return src[start : src.index("\n}\n", start)]


CHAT = text("frontend/docks/ChatDock.cpp.hpp")
INI = text("frontend/data/locale/en-US.ini")


class Reconnect(unittest.TestCase):
    def test_a_silent_connection_is_noticed(self) -> None:
        # A dropped line leaves the socket "connected": only asking shows it.
        quiet = body(CHAT, "void ChatDock::ChatQuiet()")
        self.assertIn('socket->write("PING', quiet)
        self.assertIn("OnSocketGone();", quiet)
        self.assertIn("chatWatchdog->start(", body(CHAT, "void ChatDock::OpenSocket()"))
        self.assertIn("chatWatchdog->start(", body(CHAT, "void ChatDock::OnReadyRead()"))
        self.assertIn("chatWatchdog->stop();", body(CHAT, "void ChatDock::Disconnect()"))

    def test_sends_cannot_hang(self) -> None:
        self.assertIn("setTransferTimeout(", body(CHAT, "void ChatDock::SendChat("))
        self.assertIn("setTransferTimeout(", body(CHAT, "void ChatDock::Helix("))

    def test_an_offline_start_checks_twitch_again(self) -> None:
        joined = CHAT[CHAT.index("case OBS_CHAT_EVENT_JOINED:") :]
        self.assertIn("ValidateTwitch();", joined[: joined.index("break;")])


class Tools(unittest.TestCase):
    def test_sign_in_asks_for_the_scopes(self) -> None:
        for scope in (
            "channel:manage:raids",
            "moderator:manage:banned_users",
            "moderator:manage:chat_messages",
        ):
            self.assertIn(scope, CHAT)

    def test_typed_commands_are_not_sent_as_chat(self) -> None:
        self.assertIn("RunCommand(", body(CHAT, "void ChatDock::SendTyped()"))
        self.assertIn("obs_chat_command(", body(CHAT, "bool ChatDock::RunCommand("))

    def test_deleting_never_clears_the_chat(self) -> None:
        # Helix clears the whole chat when message_id is missing.
        delete = body(CHAT, "void ChatDock::DeleteMessage(")
        self.assertLess(delete.index("isEmpty()"), delete.index("Helix("))

    def test_ban_from_the_menu_asks_first(self) -> None:
        menu = body(CHAT, "void ChatDock::AddModerationActions(")
        self.assertIn("OBSMessageBox::question(", menu)
        self.assertIn('platform != "twitch"', menu)

    def test_raid_bar_can_cancel(self) -> None:
        self.assertIn("&ChatDock::CancelRaid", CHAT)
        self.assertIn('"https://api.twitch.tv/helix/raids', CHAT)

    def test_strings(self) -> None:
        for key in (
            "Raid.Start", "Raid.Countdown", "Raid.Cancel", "Raid.OwnOnly", "Mod.Delete", "Mod.Timeout",
            "Mod.Ban", "Mod.BanAsk", "Mod.Unban", "Mod.Reconnect", "Command.Unknown",
        ):  # fmt: skip
            self.assertIn(f"DROBS.Chat.{key}=", INI)


class Categories(unittest.TestCase):
    def test_results_show_box_art(self) -> None:
        bar = text("frontend/docks/StreamInfoBar.cpp.hpp")
        self.assertIn("LoadBoxArt(", bar)
        self.assertIn("setIcon(", bar)

    def test_a_typed_category_must_be_picked(self) -> None:
        save = body(text("frontend/docks/StreamInfoBar.cpp.hpp"), "void StreamInfoDialog::Save()")
        self.assertIn("DROBS.StreamInfo.PickCategory", save)
        self.assertIn("DROBS.StreamInfo.PickCategory=", INI)


if __name__ == "__main__":
    unittest.main()

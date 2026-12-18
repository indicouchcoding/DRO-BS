"""DRO-BS: Twitch EventSub puts follows, channel point redemptions, hype
trains, polls and predictions into the Activity dock (rust/obs-chat parses;
frontend/docks/WebSocketClient carries the socket)."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8")


class EventSub(unittest.TestCase):
    def test_sign_in_asks_for_the_event_scopes(self):
        chat = text("frontend/docks/ChatDock.cpp.hpp")
        for scope in (
            "channel:read:redemptions",
            "channel:read:hype_train",
            "channel:read:polls",
            "channel:read:predictions",
        ):
            self.assertIn(scope, chat)

    def test_chat_dock_subscribes_on_welcome(self):
        chat = text("frontend/docks/ChatDock.cpp.hpp")
        self.assertIn('"wss://eventsub.wss.twitch.tv/ws"', chat)
        self.assertIn("obs_chat_eventsub_subscriptions(", chat)
        self.assertIn('"https://api.twitch.tv/helix/eventsub/subscriptions"', chat)
        welcome = chat.index("case OBS_CHAT_EVENTSUB_WELCOME:")
        self.assertIn("SubscribeEventSub(first);", chat[welcome : welcome + 400])
        # Follow polling stops once EventSub delivers follows.
        self.assertIn('type == "channel.follow"', chat)

    def test_websocket_client_is_built(self):
        self.assertIn(
            '#include "frontend/docks/WebSocketClient.cpp.hpp"',
            text("frontend/build/frontend.chat+.hpp.cpp"),
        )
        self.assertIn('"docks/WebSocketClient.hpp"', text("frontend/build/source-sets.json"))
        client = text("frontend/docks/WebSocketClient.cpp.hpp")
        self.assertIn("258EAFA5-E914-47DA-95CA-C5AB0DC85B11", client)
        self.assertIn("obs_chat_ws_reader_next(", client)

    def test_activity_strings(self):
        ini = text("frontend/data/locale/en-US.ini")
        for key in ("Redeemed", "RedeemedWith", "HypeTrainBegin", "HypeTrainEnd", "Poll", "Prediction", "Won"):
            self.assertIn(f"DROBS.Activity.{key}=", ini)


if __name__ == "__main__":
    unittest.main()

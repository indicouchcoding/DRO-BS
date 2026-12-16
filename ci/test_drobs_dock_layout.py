#!/usr/bin/env -S uv run --script
"""The DRO-BS dock layout ("Scene Deck" design) and its Activity dock.

    uv run python -m unittest ci/test_drobs_dock_layout.py

UI stage 3. Reset Docks (and a new install's first start) arranges the docks
as the design: Destinations, the controls, Layers and the transitions down
the left; the mixer under the canvas; Activity right of the canvas and Chat
at the far right. The scene deck shows the scenes, so their dock waits in
the Docks menu. Activity lists the subs, gifts, raids and cheers the Chat
dock reads.
"""

from __future__ import annotations

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


class DockLayout(unittest.TestCase):
    def test_reset_docks_applies_the_drobs_layout(self) -> None:
        docks = text("frontend/widgets/OBSBasic_Docks.cpp.hpp")
        reset = docks[docks.index("void OBSBasic::on_resetDocks_triggered") :]
        reset = reset[: reset.index("\n}\n")]
        self.assertLess(reset.index("dockLayout->Reset();"), reset.index("ApplyDrobsDockLayout();"))

    def test_layout_places_every_dock(self) -> None:
        layout = text("frontend/widgets/OBSBasic_DrobsLayout.cpp.hpp")
        for needle in (
            '"drobsMultistreamDock"',
            '"drobsActivityDock"',
            '"drobsChatDock"',
            "ui->scenesDock->setVisible(false)",
            "splitDockWidget(activity, chat, Qt::Horizontal)",
            "addDockWidget(Qt::BottomDockWidgetArea, ui->mixerDock)",
            # The model must take the new layout, or a window change brings
            # the old one back (obs-rust/obs-studio#5230).
            "dockLayout->Start(nullptr, saveState())",
        ):
            self.assertIn(needle, layout)
        self.assertIn(
            '#include "frontend/widgets/OBSBasic_DrobsLayout.cpp.hpp"',
            text("frontend/build/frontend.widgets-2+.hpp.cpp"),
        )


class ActivityDock(unittest.TestCase):
    def test_registered_with_the_chat_group(self) -> None:
        self.assertIn(
            '#include "frontend/docks/ActivityDock.cpp.hpp"',
            text("frontend/build/frontend.chat+.hpp.cpp"),
        )
        self.assertIn('"docks/ActivityDock.hpp"', text("frontend/build/source-sets.json"))
        self.assertIn(
            '#include "frontend/docks/ActivityDock.hpp"',
            text("frontend/build/frontend-chat.pch.hpp"),
        )

    def test_chat_feeds_it(self) -> None:
        chat = text("frontend/docks/ChatDock.hpp")
        self.assertIn("void Activity(", chat)
        basic = text("frontend/widgets/OBSBasic.cpp.hpp")
        self.assertIn("&ChatDock::Activity", basic)
        self.assertIn("&ActivityDock::Add", basic)

    def test_lists_name_and_action_only(self) -> None:
        locale = text("frontend/data/locale/en-US.ini")
        for key in (
            "DROBS.Activity=",
            "DROBS.Activity.Sub=",
            "DROBS.Activity.Resub=",
            "DROBS.Activity.Gift=",
            "DROBS.Activity.GiftBomb=",
            "DROBS.Activity.Raid=",
            "DROBS.Activity.Cheer=",
        ):
            self.assertIn(key, locale)


if __name__ == "__main__":
    unittest.main()

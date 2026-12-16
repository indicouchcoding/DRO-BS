#!/usr/bin/env -S uv run --script
"""The DRO-BS scene deck: scene tiles with live previews above the canvas.

    uv run python -m unittest ci/test_scene_deck.py

UI stage 2 of the "Scene Deck" design. The tiles reuse the frontend's
ThumbnailManager (one throttled renderer for every thumbnail, cached), so the
deck adds no render pass of its own; low-spec mode stops the live scene's
extra refreshes.
"""

from __future__ import annotations

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


class SceneDeck(unittest.TestCase):
    def test_tiles_rename_duplicate_remove_and_reorder(self) -> None:
        # The deck replaces the Scenes dock in the DRO-BS layout, so a tile's
        # right-click menu has what that dock's had.
        deck = text("frontend/components/SceneDeck.cpp.hpp")
        self.assertIn("customContextMenuRequested", deck)
        for action in ("Rename", "Duplicate", "Filters", "MoveLeft", "MoveRight", "MoveFirst", "MoveLast", "Remove"):
            self.assertIn(f"DeckSceneAction::{action}", deck)

    def test_actions_never_switch_the_live_scene(self) -> None:
        # Acting on a tile other than the live one selects it in the hidden
        # scene list with its signals blocked (no scene switch), then puts
        # the selection back; duplicating does not switch to the copy.
        main = text("frontend/widgets/OBSBasic.cpp.hpp")
        body = main[main.index("void OBSBasic::WithDeckSceneSelected") :]
        body = body[: body.index("\n}\n")]
        self.assertIn("ui->scenes->blockSignals(true)", body)
        self.assertIn("ui->sources->RefreshItems()", body)
        dup = main[main.index("void OBSBasic::DeckDuplicateScene") :]
        dup = dup[: dup.index("\n}\n")]
        self.assertIn("obs_scene_duplicate", dup)
        self.assertNotIn("SetCurrentScene", dup)

    def test_component_is_registered(self) -> None:
        self.assertTrue((ROOT / "frontend/components/SceneDeck.hpp").is_file())
        self.assertIn(
            '#include "frontend/components/SceneDeck.cpp.hpp"',
            text("frontend/build/frontend.components-3+.hpp.cpp"),
        )
        self.assertIn('"components/SceneDeck.hpp"', text("frontend/build/source-sets.json"))
        self.assertIn(
            '#include "frontend/components/SceneDeck.hpp"',
            text("frontend/build/frontend-components.pch.hpp"),
        )

    def test_tiles_use_the_shared_thumbnail_manager(self) -> None:
        deck = text("frontend/components/SceneDeck.cpp.hpp")
        self.assertIn("App()->thumbnails()->createView(", deck)
        self.assertNotIn("gs_texrender_create", deck)

    def test_low_spec_mode_stops_live_refreshes(self) -> None:
        deck = text("frontend/components/SceneDeck.cpp.hpp")
        self.assertIn("LowSpecMode()", deck)

    def test_main_window_shows_it_above_the_canvas(self) -> None:
        basic = text("frontend/widgets/OBSBasic.cpp.hpp")
        self.assertIn("new SceneDeck(", basic)
        self.assertIn("ui->verticalLayout->insertWidget(0,", basic)
        self.assertIn("DROBS.SceneDeck", text("frontend/data/locale/en-US.ini"))


if __name__ == "__main__":
    unittest.main()

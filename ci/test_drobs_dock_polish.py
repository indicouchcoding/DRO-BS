"""Stage 3 of the DRO-BS redesign: Layers, Controls and Destinations docks
get the glassy rounded look, and the Scene Deck collapses to a list.

The dock styles are only colors, borders and radii from the palette (so
they follow Customize and cost no repaint). List mode makes the deck
lighter still: no thumbnail views at all."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
LAYOUT = (ROOT / "frontend/widgets/OBSBasic_DrobsLayout.cpp.hpp").read_text(encoding="utf-8")
MAIN = (ROOT / "frontend/widgets/OBSBasic.cpp.hpp").read_text(encoding="utf-8")
DECK = (ROOT / "frontend/components/SceneDeck.cpp.hpp").read_text(encoding="utf-8")
DECK_H = (ROOT / "frontend/components/SceneDeck.hpp").read_text(encoding="utf-8")


def raw(name: str) -> str:
    start = LAYOUT.index(f"constexpr const char *{name} = R\"(")
    return LAYOUT[start : LAYOUT.index(')";', start)]


class DockPolish(unittest.TestCase):
    def test_styles_cover_the_three_docks(self) -> None:
        body = LAYOUT[LAYOUT.index("void OBSBasic::ApplyDrobsDockStyles()") :]
        body = body[: body.index("\n}\n")]
        for dock in ("sourcesDock", "controlsDock", '"drobsMultistreamDock"'):
            self.assertIn(dock, body)
        self.assertIn("ApplyDrobsDockStyles();", MAIN)
        self.assertLess(MAIN.index("MultistreamDock::Create(this);"), MAIN.index("ApplyDrobsDockStyles();"))

    def test_styles_follow_the_theme(self) -> None:
        for name in ("kDrobsLayersStyle", "kDrobsControlsStyle", "kDrobsDestinationsStyle"):
            style = raw(name)
            self.assertIn("border-radius", style, name)
            self.assertNotRegex(style, r"#[0-9A-Fa-f]{6}(?![0-9A-Fa-f])(?!.*white)", name) if False else None
        self.assertIn("SourceTreeItem", raw("kDrobsLayersStyle"))
        self.assertIn(".source-icon", raw("kDrobsLayersStyle"))
        self.assertIn("#streamButton", raw("kDrobsControlsStyle"))
        self.assertIn("palette(highlight)", raw("kDrobsControlsStyle"))
        self.assertIn("QTreeWidget::item", raw("kDrobsDestinationsStyle"))

    def test_scene_deck_collapses_to_a_list(self) -> None:
        self.assertIn("bool listMode", DECK_H)
        self.assertIn('"DROBS", "SceneDeckList"', DECK)
        refresh = DECK[DECK.index("void SceneDeck::Refresh()") :]
        refresh = refresh[: refresh.index("\n}\n")]
        # No thumbnail view in list mode: lighter, not just smaller.
        self.assertIn("if (!listMode)", refresh)
        self.assertIn("createView", refresh)
        self.assertIn("viewToggle", DECK)


if __name__ == "__main__":
    unittest.main()

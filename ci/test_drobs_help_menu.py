"""DRO-BS's Help menu and menu bar: DRO-BS's own Discord and release notes,
no website entry until there is a DRO-BS site, and no Scene Collection menu
for now (the user's call; the code stays, the menu is only hidden)."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
CONTROLS = (ROOT / "frontend/widgets/OBSBasic_MainControls.cpp.hpp").read_text(encoding="utf-8")
BRANDING = (ROOT / "frontend/widgets/OBSBasic_Branding.cpp.hpp").read_text(encoding="utf-8")


def body(name: str) -> str:
    start = CONTROLS.index(f"void OBSBasic::{name}()")
    return CONTROLS[start : CONTROLS.index("\n}\n", start)]


class HelpMenu(unittest.TestCase):
    def test_discord_is_drobs(self) -> None:
        self.assertIn('"https://discord.gg/34T5qaAjn5"', body("on_actionDiscord_triggered"))

    def test_release_notes_are_drobs(self) -> None:
        self.assertIn('"https://github.com/indicouchcoding/DRO-BS/releases"', body("on_actionReleaseNotes_triggered"))
        self.assertNotIn("obsproject", body("on_actionReleaseNotes_triggered"))

    def test_website_and_scene_collection_are_hidden(self) -> None:
        self.assertIn("ui->menuBasic_MainMenu_Help->removeAction(ui->actionWebsite)", BRANDING)
        self.assertIn("ui->menubar->removeAction(ui->sceneCollectionMenu->menuAction())", BRANDING)


if __name__ == "__main__":
    unittest.main()

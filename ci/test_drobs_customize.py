"""Customize menu (DRO-BS): three preset themes and a custom pair of
colors. Each preset is a variant of the DRO-BS theme that sets only Yami's
variables (no style rules, so no extra drawing cost), and Custom reads the
user's primary and accent from the user config."""

import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
THEMES = ROOT / "frontend/data/themes"
BRANDING = (ROOT / "frontend/widgets/OBSBasic_Branding.cpp.hpp").read_text(encoding="utf-8")
APP_THEMES = (ROOT / "frontend/OBSApp_Themes.cpp.hpp").read_text(encoding="utf-8")
PRESETS = {
    "Yami_DROBS_Midnight.ovt": ("io.github.indicouchcoding.DROBS.Midnight", "io.github.indicouchcoding.DROBS", "true"),
    "Yami_DROBS_Sakura.ovt": ("io.github.indicouchcoding.DROBS.Sakura", "com.obsproject.Yami.Light", "false"),
    "Yami_DROBS_Custom.ovt": ("io.github.indicouchcoding.DROBS.Custom", "io.github.indicouchcoding.DROBS", "true"),
}


class Customize(unittest.TestCase):
    def test_presets_are_variable_only_variants(self) -> None:
        for name, (theme_id, parent, dark) in PRESETS.items():
            text = (THEMES / name).read_text(encoding="utf-8")
            self.assertIn(f"id: '{theme_id}';", text, name)
            self.assertIn(f"extends: '{parent}';", text, name)
            self.assertIn(f"dark: '{dark}';", text, name)
            # Only @OBSThemeMeta and @OBSThemeVars blocks: no style rules.
            without = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
            blocks = re.findall(r"(@?[\w-]+)\s*\{", without)
            self.assertEqual(blocks, ["@OBSThemeMeta", "@OBSThemeVars"], name)

    def test_custom_reads_the_users_colors(self) -> None:
        custom = (THEMES / "Yami_DROBS_Custom.ovt").read_text(encoding="utf-8")
        for var in ("drobsPrimary", "drobsAccent"):
            self.assertIn(f"var(--{var})", custom)
        self.assertIn('"DROBS", "CustomPrimary"', APP_THEMES)
        self.assertIn('"DROBS", "CustomAccent"', APP_THEMES)

    def test_menu_offers_every_theme_and_custom_colors(self) -> None:
        self.assertIn('QTStr("DROBS.Customize")', BRANDING)
        for theme_id, _, _ in PRESETS.values():
            if not theme_id.endswith("Custom"):
                self.assertIn(f'"{theme_id}"', BRANDING)
        self.assertIn('"io.github.indicouchcoding.DROBS"', BRANDING)
        self.assertIn("QColorDialog::getColor", BRANDING)
        self.assertIn("insertMenu(ui->menuBasic_MainMenu_Help->menuAction()", BRANDING)


if __name__ == "__main__":
    unittest.main()

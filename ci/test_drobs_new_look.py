"""DRO-BS: someone who updates keeps their old theme and docks, so DRO-BS
offers its own look once, and changes nothing unless they say yes."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
BRANDING = (ROOT / "frontend/widgets/OBSBasic_Branding.cpp.hpp").read_text(encoding="utf-8")
MAIN = (ROOT / "frontend/widgets/OBSBasic.cpp.hpp").read_text(encoding="utf-8")
INI = (ROOT / "frontend/data/locale/en-US.ini").read_text(encoding="utf-8")


class NewLook(unittest.TestCase):
    def test_offered_once_and_only_on_yes(self) -> None:
        offer = BRANDING[BRANDING.index("void OBSBasic::OfferDrobsLook()") :]
        offer = offer[: offer.index("\n}\n")]
        self.assertIn('"DROBS", "LookOffered"', offer)
        ask = offer.index("OBSMessageBox::question(")
        self.assertLess(offer.index('config_set_bool(user, "DROBS", "LookOffered", true)'), ask)
        self.assertGreater(offer.index("ApplyDrobsTheme("), ask)
        self.assertGreater(offer.index("on_resetDocks_triggered(true)"), ask)

    def test_not_on_a_first_start_or_an_automatic_start(self) -> None:
        call = MAIN.index("&OBSBasic::OfferDrobsLook")
        condition = MAIN[MAIN.rindex("if (", 0, call) : call]
        self.assertIn("first_run", condition)
        self.assertIn("!start_requested", condition)

    def test_strings(self) -> None:
        for key in ("Title", "Text"):
            self.assertIn(f"DROBS.NewLook.{key}=", INI)


if __name__ == "__main__":
    unittest.main()

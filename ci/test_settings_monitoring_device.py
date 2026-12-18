"""Settings > Audio > Advanced: the monitoring device list.

The combo box lives on the Audio page, but since the lazily initialized
Settings tabs (#6839) only the Advanced page filled, selected and saved it,
so on the Audio page it stayed empty unless Advanced had been opened first,
and a choice made there was only saved when Advanced had been opened too.
The Audio page owns it now."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = (ROOT / "frontend/settings/OBSBasicSettings.cpp.hpp").read_text(encoding="utf-8")


def body(name: str) -> str:
    start = SRC.index(f"void OBSBasicSettings::{name}(")
    return SRC[start : SRC.index("\n}\n", start)]


class MonitoringDevice(unittest.TestCase):
    def test_combo_is_on_the_audio_page(self) -> None:
        ui = (ROOT / "frontend/forms/OBSBasicSettings.ui").read_text(encoding="utf-8")
        self.assertGreater(ui.index('name="monitoringDevice"'), ui.index('name="audioPage"'))

    def test_audio_page_fills_and_selects_it(self) -> None:
        self.assertIn("FillAudioMonitoringDevices()", body("InitAudioPage"))
        self.assertNotIn("FillAudioMonitoringDevices()", body("InitAdvancedPage"))
        self.assertIn("LoadMonitoringDevice()", body("LoadAudioSettings"))
        self.assertIn("ui->monitoringDevice", body("LoadMonitoringDevice"))
        self.assertNotIn("ui->monitoringDevice", body("LoadAdvancedSettings"))

    def test_a_change_saves_with_the_audio_page(self) -> None:
        self.assertIn("HookWidget(ui->monitoringDevice,     COMBO_CHANGED,  AUDIO_CHANGED)", SRC)
        self.assertIn("ui->monitoringDevice", body("SaveAudioSettings"))
        self.assertNotIn("ui->monitoringDevice", body("SaveAdvancedSettings"))


if __name__ == "__main__":
    unittest.main()

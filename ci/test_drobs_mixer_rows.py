#!/usr/bin/env -S uv run --script
"""The DRO-BS mixer row ("Scene Deck" design, UI stage 4).

    uv run python -m unittest ci/test_drobs_mixer_rows.py

A horizontal mixer shows each source on one line: mute and monitor, the
name, the meter over a full-width volume slider, the volume in dB. Upstream's
two-line horizontal layout and its vertical layout stay, the first behind
DROBS/MixerRows=false.
"""

from __future__ import annotations

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


class MixerRows(unittest.TestCase):
    def control(self) -> str:
        return text("frontend/components/VolumeControl.cpp.hpp")

    def test_horizontal_mixer_uses_the_row(self) -> None:
        source = self.control()
        layout = source[source.index("void VolumeControl::setLayoutVertical") :]
        layout = layout[: layout.index("\n}\n")]
        self.assertIn("} else if (DrobsMixerRows()) {", layout)
        self.assertIn("buildDrobsRow(newLayout);", layout)

    def test_row_is_one_line_with_the_meter_over_the_slider(self) -> None:
        source = self.control()
        row = source[source.index("void VolumeControl::buildDrobsRow") :]
        row = row[: row.index("\n}\n")]
        self.assertIn("newLayout->setDirection(QBoxLayout::LeftToRight);", row)
        self.assertLess(row.index("meterLayout->addWidget(volumeMeter);"), row.index("meterLayout->addWidget(slider);"))
        for widget in ("muteButton", "monitorButton", "meterFrame", "volumeLabel"):
            self.assertIn(f"newLayout->addWidget({widget}", row)

    def test_can_be_turned_off(self) -> None:
        self.assertIn('"MixerRows"', self.control())
        self.assertIn("void buildDrobsRow(QBoxLayout *newLayout);", text("frontend/components/VolumeControl.hpp"))


if __name__ == "__main__":
    unittest.main()

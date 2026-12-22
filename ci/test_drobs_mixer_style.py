"""DRO-BS mixer redesign (stage 2): rounded, glassy level bars and styled
rows, buttons and sliders, only in DRO-BS's one-line mixer rows.

The bars stay cheap: each frame draws at most two antialiased rounded rects
per channel, the bed is drawn once into the cached background, and the
repaint rate is unchanged. The row styles read the palette, so they follow
the theme (Customize)."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
METER = (ROOT / "frontend/components/VolumeMeter.cpp.hpp").read_text(encoding="utf-8")
METER_H = (ROOT / "frontend/components/VolumeMeter.hpp").read_text(encoding="utf-8")
CONTROL = (ROOT / "frontend/components/VolumeControl.cpp.hpp").read_text(encoding="utf-8")


def body(src: str, name: str) -> str:
    start = src.index(name)
    return src[start : src.index("\n}\n", start)]


class MixerStyle(unittest.TestCase):
    def test_rounded_bars_are_opt_in(self) -> None:
        self.assertIn("bool roundedBars{false};", METER_H)
        self.assertIn("void setRoundedBars(bool rounded);", METER_H)
        row = body(CONTROL, "void VolumeControl::buildDrobsRow")
        self.assertIn("volumeMeter->setRoundedBars(true)", row)

    def test_bar_is_one_rounded_rect_plus_sheen(self) -> None:
        bar = body(METER, "void VolumeMeter::paintRoundedBar")
        self.assertEqual(bar.count("drawRoundedRect"), 2)
        self.assertNotIn("update(", bar)
        self.assertIn("paintRoundedBar(", body(METER, "void VolumeMeter::paintEvent"))

    def test_bed_is_cached(self) -> None:
        self.assertIn("paintRoundedBed(", body(METER, "void VolumeMeter::updateBackgroundCache"))
        self.assertIn("drawRoundedRect", body(METER, "void VolumeMeter::paintRoundedBed"))

    def test_row_style_follows_the_theme(self) -> None:
        self.assertIn("kDrobsMixerRowStyle", CONTROL)
        style = CONTROL[CONTROL.index("kDrobsMixerRowStyle") :]
        style = style[: style.index(")\";")]
        self.assertIn("palette(highlight)", style)
        for part in (".btn-mute", ".btn-monitor", "QSlider::handle:horizontal", ".mixer-category"):
            self.assertIn(part, style)

    def test_vertical_mixer_has_the_same_look(self) -> None:
        layout = body(CONTROL, "void VolumeControl::setLayoutVertical")
        vertical = layout[layout.index("if (verticalLayout)") : layout.index("} else if (DrobsMixerRows())")]
        self.assertIn("volumeMeter->setRoundedBars(true)", vertical)
        self.assertIn("setStyleSheet(kDrobsMixerRowStyle)", vertical)
        style = CONTROL[CONTROL.index("kDrobsMixerRowStyle") :]
        style = style[: style.index(")\";")]
        self.assertIn("QSlider::groove:vertical", style)
        self.assertIn("QSlider::handle:vertical", style)
        # The vertical bars are rounded too, not only the horizontal ones.
        self.assertNotIn("roundedBars && !vertical", METER)

    def test_monitor_sits_beside_mute(self) -> None:
        row = body(CONTROL, "void VolumeControl::buildDrobsRow")
        self.assertLess(row.index("addWidget(muteButton)"), row.index("addWidget(monitorButton)"))
        self.assertEqual(row.index("addWidget(monitorButton)") - row.index("addWidget(muteButton)"),
                         len("addWidget(muteButton);\n\tnewLayout->"))


if __name__ == "__main__":
    unittest.main()

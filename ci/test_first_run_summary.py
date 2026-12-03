#!/usr/bin/env -S uv run --script
"""DROBS's first-run setup describes the recommended settings in plain words.

    uv run --script ci/test_first_run_summary.py

Compiles and runs frontend/tests/test_first_run_summary.cpp against
frontend/utility/FirstRunSummary.hpp (plain C++, no Qt or OBS), and checks the
first launch opens DROBS's setup instead of going straight to the
Auto-Configuration Wizard.
"""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class FirstRunSummaryTest(unittest.TestCase):
    def test_summary_lines(self):
        with tempfile.TemporaryDirectory(prefix="drobs-first-run-") as scratch:
            executable = Path(scratch) / "summary"
            subprocess.run(
                ["c++", "-std=c++17", str(ROOT / "frontend/tests/test_first_run_summary.cpp"), "-o", str(executable)],
                check=True,
            )
            subprocess.run([str(executable)], check=True)

    def test_first_launch_opens_drobs_setup(self):
        source = (ROOT / "frontend/widgets/OBSBasic.cpp.hpp").read_text()
        start = source.index("if (ShowFirstRunWizard(")
        block = source[start : source.index("\n\t}\n", start)]
        self.assertIn("RunDrobsFirstRun(this)", block)
        self.assertIn("DrobsFirstRunChoice::FullWizard", block)
        self.assertIn("on_autoConfigure_triggered()", block)


if __name__ == "__main__":
    sys.exit(unittest.main())

"""DRO-BS Test Stream: a toggle in Controls sends the main stream to Twitch's
bandwidth test, which viewers do not see. The mistake to prevent is going
live by accident, so the test key lives in a separate private service, other
destinations stay off, and a service that has no test mode is refused."""

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


def body(src: str, name: str) -> str:
    start = src.index(name)
    return src[start : src.index("\n}\n", start)]


class TestStream(unittest.TestCase):
    def setUp(self) -> None:
        self.streaming = text("frontend/widgets/OBSBasic_Streaming.cpp.hpp")
        self.controls = text("frontend/widgets/OBSBasicControls.cpp.hpp")

    def test_start_uses_a_private_service_with_the_test_key(self) -> None:
        make = body(self.streaming, "OBSServiceAutoRelease OBSBasic::MakeTestStreamService()")
        self.assertIn("obs_multistream_test_key(", make)
        self.assertIn("obs_service_create_private(", make)
        # The saved service never carries the test key.
        self.assertNotIn("obs_service_update(", make)
        start = body(self.streaming, "void OBSBasic::StartStreaming()")
        self.assertIn("SetupStreaming(StreamServiceInUse()", start)
        self.assertIn("StartStreaming(StreamServiceInUse())", start)

    def test_a_refused_test_never_starts_a_real_stream(self) -> None:
        start = body(self.streaming, "void OBSBasic::StartStreaming()")
        refuse = start[start.index("if (testStream)") :]
        refuse = refuse[: refuse.index("SetPlainRtmp")]
        self.assertIn("if (!testStreamService)", refuse)
        self.assertIn("return;", refuse)

    def test_toggle_is_fixed_while_streaming(self) -> None:
        toggle = body(self.streaming, "void OBSBasic::SetTestStream(bool on)")
        self.assertIn("outputHandler->StreamingActive() || streamingStarting", toggle)

    def test_other_destinations_stay_off(self) -> None:
        dock = text("frontend/docks/MultistreamDock.cpp.hpp")
        started = dock[dock.index("case OBS_FRONTEND_EVENT_STREAMING_STARTED:") :]
        started = started[: started.index("StartAll()")]
        self.assertIn("TestStreamRunning()", started)

    def test_controls_say_it_is_a_test(self) -> None:
        self.assertIn('"testStreamButton"', self.controls)
        self.assertIn('"DROBS.TestStream.Start"', self.controls)
        self.assertIn('"DROBS.TestStream.Stop"', self.controls)
        self.assertIn("state-test", text("frontend/widgets/OBSBasic_DrobsLayout.cpp.hpp"))
        ini = text("frontend/data/locale/en-US.ini")
        for key in ("Toggle", "Tip", "Start", "Stop", "TwitchOnly", "Title"):
            self.assertIn(f"DROBS.TestStream.{key}=", ini)


if __name__ == "__main__":
    unittest.main()

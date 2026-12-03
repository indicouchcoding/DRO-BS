#include "../utility/FirstRunSummary.hpp"

#include <cassert>

int main()
{
	assert(FirstRunEncoderName("nvenc", "") == "NVIDIA NVENC (graphics card)");
	assert(FirstRunEncoderName("qsv", "") == "Intel Quick Sync (graphics chip)");
	assert(FirstRunEncoderName("amd", "") == "AMD AMF (graphics card)");
	assert(FirstRunEncoderName("x264", "veryfast") == "x264 (processor, veryfast preset)");
	assert(FirstRunEncoderName("x264", "") == "x264 (processor)");
	assert(FirstRunEncoderName("obs_new_thing", "") == "obs_new_thing");

	assert(FirstRunResolution(1920, 1080, 1920, 1080) == "1920x1080");
	assert(FirstRunResolution(1920, 1080, 1280, 720) == "1920x1080, streamed and recorded at 1280x720");

	auto low = FirstRunSummary("x264", "superfast", 1920, 1080, 1280, 720, 30, 2500, true);
	assert(low.size() == 4);
	assert(low[0] == "Video: 1920x1080, streamed and recorded at 1280x720 at 30 FPS");
	assert(low[1] == "Encoder: x264 (processor, superfast preset)");
	assert(low[2] == "Stream quality: 2500 kbps");
	assert(low[3] == "Low-spec mode: on (lighter preview and effects)");

	auto high = FirstRunSummary("nvenc", "", 2560, 1440, 1920, 1080, 60, 0, false);
	assert(high.size() == 3);
	assert(high[2] == "Low-spec mode: off");
}

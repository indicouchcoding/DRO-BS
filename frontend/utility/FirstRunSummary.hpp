#pragma once

/* DROBS first-run setup: the lines that tell a new user, in plain words, what
 * "Use recommended settings" will set (dialogs/DrobsFirstRun.cpp.hpp). The
 * decisions themselves come from HardwareProfile.hpp's RecommendSettings;
 * this only words them. Plain C++ so ci/test_first_run_summary.py can check
 * it without Qt or OBS. */

#include <cstdint>
#include <string>
#include <vector>

/* A SIMPLE_ENCODER_* key ("nvenc", "qsv", "amd", "apple_h264", "x264") as a
 * user reads it. */
inline std::string FirstRunEncoderName(const std::string &encoder, const std::string &x264Preset)
{
	if (encoder == "nvenc") {
		return "NVIDIA NVENC (graphics card)";
	}
	if (encoder == "qsv") {
		return "Intel Quick Sync (graphics chip)";
	}
	if (encoder == "amd") {
		return "AMD AMF (graphics card)";
	}
	if (encoder == "apple_h264") {
		return "Apple VideoToolbox (hardware)";
	}
	if (encoder == "x264") {
		return x264Preset.empty() ? std::string("x264 (processor)")
					  : "x264 (processor, " + x264Preset + " preset)";
	}
	return encoder;
}

/* "1920x1080", or "1920x1080, shown as 1280x720" when the output is scaled. */
inline std::string FirstRunResolution(uint32_t baseCX, uint32_t baseCY, uint32_t outputCX, uint32_t outputCY)
{
	std::string base = std::to_string(baseCX) + "x" + std::to_string(baseCY);
	if (baseCX == outputCX && baseCY == outputCY) {
		return base;
	}
	return base + ", streamed and recorded at " + std::to_string(outputCX) + "x" + std::to_string(outputCY);
}

inline std::vector<std::string> FirstRunSummary(const std::string &encoder, const std::string &x264Preset,
						uint32_t baseCX, uint32_t baseCY, uint32_t outputCX, uint32_t outputCY,
						uint32_t fps, int videoBitrate, bool lowSpec)
{
	std::vector<std::string> lines;
	lines.push_back("Video: " + FirstRunResolution(baseCX, baseCY, outputCX, outputCY) + " at " +
			std::to_string(fps) + " FPS");
	lines.push_back("Encoder: " + FirstRunEncoderName(encoder, x264Preset));
	if (videoBitrate > 0) {
		lines.push_back("Stream quality: " + std::to_string(videoBitrate) + " kbps");
	}
	lines.push_back(lowSpec ? "Low-spec mode: on (lighter preview and effects)" : "Low-spec mode: off");
	return lines;
}

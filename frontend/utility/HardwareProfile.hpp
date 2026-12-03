#pragma once

/* DROBS on weak PCs: what this PC is, what it should stream with, and when
 * frames are dropping. The decisions are rust/obs-hardware-profile; without
 * the frontend's Rust a plain fallback recommends the current canvas on the
 * best encoder and the drop monitor stays quiet.
 *
 * The first-run setup calls DetectHardwareProfile, RecommendSettings and
 * ApplyRecommendedSettings; Tools > Optimize for This PC does the same. */

#include <QString>

#include <cstdint>
#include <string>
#include <vector>

struct HardwareGpu {
	std::string name;
	uint32_t vendorId = 0;
	uint64_t vramMB = 0;
};

struct HardwareProfile {
	std::string cpuName;
	int physicalCores = 0;
	int logicalCores = 0;
	uint64_t ramMB = 0;
	std::vector<HardwareGpu> gpus;
	/* The primary monitor in pixels; 0x0 when unknown. */
	uint32_t monitorCX = 0;
	uint32_t monitorCY = 0;
	/* The hardware H.264 encoders this build can open. */
	bool nvenc = false;
	bool qsv = false;
	bool amf = false;
	bool apple = false;
};

enum class HardwareTier { Low, Mid, High };

struct RecommendedSettings {
	HardwareTier tier = HardwareTier::Mid;
	/* A Simple output encoder (SIMPLE_ENCODER_*): "nvenc", "qsv", "amd",
	 * "apple_h264" or "x264". */
	std::string encoder = "x264";
	/* The x264 preset, used when encoder is "x264". */
	std::string x264Preset = "veryfast";
	uint32_t baseCX = 1920;
	uint32_t baseCY = 1080;
	uint32_t outputCX = 1280;
	uint32_t outputCY = 720;
	uint32_t fps = 30;
	int videoBitrate = 2500; /* Kbps */
	bool lowSpec = false;
};

/* CPU, memory, GPUs, the primary monitor and the hardware encoders. Call on
 * the UI thread after the modules are loaded. */
HardwareProfile DetectHardwareProfile();

RecommendedSettings RecommendSettings(const HardwareProfile &profile);

/* Writes `settings` to the current profile (Simple output: encoder, x264
 * preset, bitrate, recording with the stream encoder; video: canvas, output,
 * fps), resets video and outputs, and turns low-spec mode on or off. False,
 * and nothing changes, while an output is active. */
bool ApplyRecommendedSettings(const RecommendedSettings &settings);

/* One line each, for a dialog or a wizard page. */
QString DescribeHardware(const HardwareProfile &profile);
QString DescribeRecommendation(const RecommendedSettings &settings);

/* Watches the last ten seconds of rendering lag, encoder skips and network
 * drops (see rust/obs-hardware-profile). */
class FrameDropMonitor {
public:
	enum class Cause { None, Rendering, Encoding, Network };

	FrameDropMonitor();
	~FrameDropMonitor();
	FrameDropMonitor(const FrameDropMonitor &) = delete;
	FrameDropMonitor &operator=(const FrameDropMonitor &) = delete;

	/* Whether this build warns at all (it has the frontend's Rust). */
	static bool Available();

	/* Reads libobs' counters and the stream output's (NULL when not
	 * streaming); call about once a second. */
	Cause Sample(struct obs_output *streamOutput);

	/* The share of frames, in percent, the warned cause dropped. */
	double Percent() const;

private:
	struct obs_drop_monitor *monitor = nullptr;
};

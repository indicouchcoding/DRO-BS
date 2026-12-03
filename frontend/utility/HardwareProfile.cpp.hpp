#include "frontend/build/frontend-hardware-profile.pch.hpp"

namespace {

bool HasEncoder(const char *wanted)
{
	size_t idx = 0;
	const char *id;
	while (obs_enum_encoder_types(idx++, &id)) {
		if (strcmp(id, wanted) == 0) {
			return true;
		}
	}
	return false;
}

const char *EncoderKey(bool nvenc, bool qsv, bool amf, bool apple)
{
	if (nvenc) {
		return SIMPLE_ENCODER_NVENC;
	}
	if (qsv) {
		return SIMPLE_ENCODER_QSV;
	}
	if (amf) {
		return SIMPLE_ENCODER_AMD;
	}
	if (apple) {
		return SIMPLE_ENCODER_APPLE_H264;
	}
	return SIMPLE_ENCODER_X264;
}

QString EncoderName(const std::string &key)
{
	if (key == SIMPLE_ENCODER_NVENC) {
		return QStringLiteral("NVIDIA NVENC");
	}
	if (key == SIMPLE_ENCODER_QSV) {
		return QStringLiteral("Intel Quick Sync");
	}
	if (key == SIMPLE_ENCODER_AMD) {
		return QStringLiteral("AMD AMF");
	}
	if (key == SIMPLE_ENCODER_APPLE_H264) {
		return QStringLiteral("Apple VideoToolbox");
	}
	return QStringLiteral("x264");
}

#ifdef OBS_HARDWARE_PROFILE
const char *PresetName(int preset)
{
	switch (preset) {
	case OBS_X264_PRESET_ULTRAFAST:
		return "ultrafast";
	case OBS_X264_PRESET_SUPERFAST:
		return "superfast";
	default:
		return "veryfast";
	}
}

HardwareTier TierOf(int tier)
{
	switch (tier) {
	case OBS_HARDWARE_TIER_LOW:
		return HardwareTier::Low;
	case OBS_HARDWARE_TIER_HIGH:
		return HardwareTier::High;
	default:
		return HardwareTier::Mid;
	}
}
#endif

} // namespace

HardwareProfile DetectHardwareProfile()
{
	HardwareProfile profile;

	GoLiveApi::Capabilities caps{};
	system_info(caps);
	profile.cpuName = caps.cpu.name.value_or("");
	profile.physicalCores = caps.cpu.physical_cores;
	profile.logicalCores = caps.cpu.logical_cores;
	profile.ramMB = caps.memory.total / (uint64_t(1024) * 1024);
	if (caps.gpu) {
		for (const GoLiveApi::Gpu &gpu : *caps.gpu) {
			profile.gpus.push_back(
				{gpu.model, gpu.vendor_id, gpu.dedicated_video_memory / (uint64_t(1024) * 1024)});
		}
	}

	if (QScreen *screen = QGuiApplication::primaryScreen()) {
		const QSize size = screen->size() * screen->devicePixelRatio();
		profile.monitorCX = static_cast<uint32_t>(std::max(size.width(), 0));
		profile.monitorCY = static_cast<uint32_t>(std::max(size.height(), 0));
	}

	/* The plugins register an encoder only when the hardware can open it
	 * (the Auto-Configuration Wizard asks the same way). */
	profile.nvenc = HasEncoder("obs_nvenc_h264_tex") || HasEncoder("ffmpeg_nvenc");
	profile.qsv = HasEncoder("obs_qsv11_v2") || HasEncoder("obs_qsv11");
	profile.amf = HasEncoder("h264_texture_amf");
	profile.apple = HasEncoder("com.apple.videotoolbox.videoencoder.ave.avc");
	return profile;
}

RecommendedSettings RecommendSettings(const HardwareProfile &profile)
{
	RecommendedSettings out;
	out.encoder = EncoderKey(profile.nvenc, profile.qsv, profile.amf, profile.apple);
#ifdef OBS_HARDWARE_PROFILE
	obs_hardware_info info{};
	info.physical_cores = static_cast<uint32_t>(std::max(profile.physicalCores, 0));
	info.logical_cores = static_cast<uint32_t>(std::max(profile.logicalCores, 0));
	info.ram_mb = profile.ramMB;
	info.monitor_cx = profile.monitorCX;
	info.monitor_cy = profile.monitorCY;
	info.nvenc = profile.nvenc;
	info.qsv = profile.qsv;
	info.amf = profile.amf;
	info.apple = profile.apple;

	obs_hardware_recommendation rec{};
	obs_hardware_recommend(&info, &rec);
	out.tier = TierOf(rec.tier);
	out.x264Preset = PresetName(rec.x264_preset);
	out.baseCX = rec.base_cx;
	out.baseCY = rec.base_cy;
	out.outputCX = rec.output_cx;
	out.outputCY = rec.output_cy;
	out.fps = rec.fps;
	out.videoBitrate = static_cast<int>(rec.video_bitrate);
	out.lowSpec = rec.low_spec;
#else
	/* No Rust: keep the canvas, 720p30 on the best encoder. */
	if (profile.monitorCX && profile.monitorCY) {
		out.baseCX = profile.monitorCX;
		out.baseCY = profile.monitorCY;
		out.outputCY = std::min<uint32_t>(720, profile.monitorCY) & ~1u;
		out.outputCX = static_cast<uint32_t>(uint64_t(out.baseCX) * out.outputCY / out.baseCY) & ~1u;
	}
#endif
	return out;
}

bool ApplyRecommendedSettings(const RecommendedSettings &settings)
{
	OBSBasic *main = OBSBasic::Get();
	if (!main || main->Active()) {
		return false;
	}

	config_t *config = main->Config();
	config_set_string(config, "Output", "Mode", "Simple");
	config_set_string(config, "SimpleOutput", "StreamEncoder", settings.encoder.c_str());
	config_set_string(config, "SimpleOutput", "Preset", settings.x264Preset.c_str());
	config_set_int(config, "SimpleOutput", "VBitrate", settings.videoBitrate);
	/* One encoder for both: a recording costs nothing extra. */
	config_set_string(config, "SimpleOutput", "RecQuality", "Stream");
	config_remove_value(config, "SimpleOutput", "UseAdvanced");

	config_set_uint(config, "Video", "BaseCX", settings.baseCX);
	config_set_uint(config, "Video", "BaseCY", settings.baseCY);
	config_set_uint(config, "Video", "OutputCX", settings.outputCX);
	config_set_uint(config, "Video", "OutputCY", settings.outputCY);
	config_set_uint(config, "Video", "FPSType", 0);
	config_set_string(config, "Video", "FPSCommon", std::to_string(settings.fps).c_str());

	main->ResetVideo();
	main->ResetOutputs();
	config_save_safe(config, "tmp", nullptr);
	main->SetLowSpecMode(settings.lowSpec);

	blog(LOG_INFO, "[DROBS] Applied recommended settings: %s", QT_TO_UTF8(DescribeRecommendation(settings)));
	return true;
}

QString DescribeHardware(const HardwareProfile &profile)
{
	QStringList parts;
	if (!profile.cpuName.empty()) {
		parts << QString::fromStdString(profile.cpuName).simplified();
	}
	parts << QTStr("DROBS.Hardware.Cores").arg(profile.physicalCores).arg(profile.logicalCores);
	parts << QTStr("DROBS.Hardware.Memory").arg(QString::number(double(profile.ramMB) / 1024.0, 'f', 1));
	for (const HardwareGpu &gpu : profile.gpus) {
		QString name = QString::fromStdString(gpu.name);
		if (gpu.vramMB >= 512) {
			name += QStringLiteral(" (%1 GB)").arg(QString::number(double(gpu.vramMB) / 1024.0, 'f', 0));
		}
		parts << name;
	}
	return parts.join(QStringLiteral(" · "));
}

QString DescribeRecommendation(const RecommendedSettings &settings)
{
	QString encoder = EncoderName(settings.encoder);
	if (settings.encoder == SIMPLE_ENCODER_X264) {
		encoder += QStringLiteral(" (%1)").arg(QString::fromStdString(settings.x264Preset));
	}
	QStringList parts{
		encoder, QTStr("DROBS.Hardware.Output").arg(settings.outputCX).arg(settings.outputCY).arg(settings.fps),
		QStringLiteral("%1 Kbps").arg(settings.videoBitrate)};
	if (settings.lowSpec) {
		parts << QTStr("DROBS.LowSpec.On");
	}
	return parts.join(QStringLiteral(" · "));
}

FrameDropMonitor::FrameDropMonitor()
{
#ifdef OBS_HARDWARE_PROFILE
	monitor = obs_drop_monitor_create();
#endif
}

FrameDropMonitor::~FrameDropMonitor()
{
#ifdef OBS_HARDWARE_PROFILE
	obs_drop_monitor_destroy(monitor);
#endif
}

bool FrameDropMonitor::Available()
{
#ifdef OBS_HARDWARE_PROFILE
	return true;
#else
	return false;
#endif
}

FrameDropMonitor::Cause FrameDropMonitor::Sample(obs_output_t *streamOutput)
{
#ifdef OBS_HARDWARE_PROFILE
	obs_drop_counters counters{};
	counters.render_total = obs_get_total_frames();
	counters.render_lagged = obs_get_lagged_frames();
	uint32_t total = 0, skipped = 0;
	obs_get_video_frame_counts(&total, &skipped);
	counters.encode_total = total;
	counters.encode_skipped = skipped;
	if (streamOutput) {
		counters.network_total = static_cast<uint64_t>(std::max(obs_output_get_total_frames(streamOutput), 0));
		counters.network_dropped =
			static_cast<uint64_t>(std::max(obs_output_get_frames_dropped(streamOutput), 0));
	}
	switch (obs_drop_monitor_sample(monitor, &counters)) {
	case OBS_DROP_CAUSE_RENDERING:
		return Cause::Rendering;
	case OBS_DROP_CAUSE_ENCODING:
		return Cause::Encoding;
	case OBS_DROP_CAUSE_NETWORK:
		return Cause::Network;
	default:
		return Cause::None;
	}
#else
	(void)streamOutput;
	return Cause::None;
#endif
}

double FrameDropMonitor::Percent() const
{
#ifdef OBS_HARDWARE_PROFILE
	return obs_drop_monitor_percent(monitor);
#else
	return 0.0;
#endif
}

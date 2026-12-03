#pragma once

/* C ABI of rust/obs-hardware-profile (src/ffi/mod.rs), linked into the
 * frontend through rust/obs-frontend when OBS_HARDWARE_PROFILE is defined.
 * DROBS: hardware tiers, the encoder auto-pick, recommended output settings
 * and the live dropped-frames warning. Call it from the UI thread. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBS_HARDWARE_TIER_LOW 0
#define OBS_HARDWARE_TIER_MID 1
#define OBS_HARDWARE_TIER_HIGH 2

#define OBS_HARDWARE_ENCODER_X264 0
#define OBS_HARDWARE_ENCODER_NVENC 1
#define OBS_HARDWARE_ENCODER_QSV 2
#define OBS_HARDWARE_ENCODER_AMF 3
#define OBS_HARDWARE_ENCODER_APPLE 4

#define OBS_X264_PRESET_VERYFAST 0
#define OBS_X264_PRESET_SUPERFAST 1
#define OBS_X264_PRESET_ULTRAFAST 2

#define OBS_DROP_CAUSE_NONE 0
#define OBS_DROP_CAUSE_RENDERING 1
#define OBS_DROP_CAUSE_ENCODING 2
#define OBS_DROP_CAUSE_NETWORK 3

/* What the frontend detected. monitor_cx/cy 0 is unknown (1920x1080). */
struct obs_hardware_info {
	uint32_t physical_cores;
	uint32_t logical_cores;
	uint64_t ram_mb;
	uint32_t monitor_cx;
	uint32_t monitor_cy;
	bool nvenc;
	bool qsv;
	bool amf;
	bool apple;
};

struct obs_hardware_recommendation {
	int tier;        /* OBS_HARDWARE_TIER_* */
	int encoder;     /* OBS_HARDWARE_ENCODER_* */
	int x264_preset; /* OBS_X264_PRESET_*, used with x264 */
	uint32_t base_cx;
	uint32_t base_cy;
	uint32_t output_cx;
	uint32_t output_cy;
	uint32_t fps;
	uint32_t video_bitrate; /* Kbps */
	bool low_spec;
};

/* libobs' cumulative frame counters; network_* are 0 when not streaming. */
struct obs_drop_counters {
	uint64_t render_total;
	uint64_t render_lagged;
	uint64_t encode_total;
	uint64_t encode_skipped;
	uint64_t network_total;
	uint64_t network_dropped;
};

struct obs_drop_monitor;

/* The settings `info` should start from. NULL `info` or `out` does nothing. */
void obs_hardware_recommend(const struct obs_hardware_info *info, struct obs_hardware_recommendation *out);

/* A monitor of the last ten seconds of dropped frames; free it with
 * obs_drop_monitor_destroy. */
struct obs_drop_monitor *obs_drop_monitor_create(void);

/* Add a sample (about once a second); returns the OBS_DROP_CAUSE_* being
 * warned about. NULL gives OBS_DROP_CAUSE_NONE. */
int obs_drop_monitor_sample(struct obs_drop_monitor *monitor, const struct obs_drop_counters *counters);

/* The share of frames, in percent, the warned cause dropped; 0 for NULL. */
double obs_drop_monitor_percent(const struct obs_drop_monitor *monitor);

void obs_drop_monitor_destroy(struct obs_drop_monitor *monitor);

#ifdef __cplusplus
}
#endif

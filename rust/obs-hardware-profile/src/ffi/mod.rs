//! C ABI for the frontend, declared in `frontend/utility/obs-hardware-profile.h`.
//! It converts types and calls the safe core; there is no logic here.

use std::ffi::c_int;

use crate::{
    DropCause, DropCounters, DropMonitor, Encoder, Hardware, Recommendation, Tier, X264Preset,
};

pub const OBS_HARDWARE_TIER_LOW: c_int = 0;
pub const OBS_HARDWARE_TIER_MID: c_int = 1;
pub const OBS_HARDWARE_TIER_HIGH: c_int = 2;

pub const OBS_HARDWARE_ENCODER_X264: c_int = 0;
pub const OBS_HARDWARE_ENCODER_NVENC: c_int = 1;
pub const OBS_HARDWARE_ENCODER_QSV: c_int = 2;
pub const OBS_HARDWARE_ENCODER_AMF: c_int = 3;
pub const OBS_HARDWARE_ENCODER_APPLE: c_int = 4;

pub const OBS_X264_PRESET_VERYFAST: c_int = 0;
pub const OBS_X264_PRESET_SUPERFAST: c_int = 1;
pub const OBS_X264_PRESET_ULTRAFAST: c_int = 2;

pub const OBS_DROP_CAUSE_NONE: c_int = 0;
pub const OBS_DROP_CAUSE_RENDERING: c_int = 1;
pub const OBS_DROP_CAUSE_ENCODING: c_int = 2;
pub const OBS_DROP_CAUSE_NETWORK: c_int = 3;

/// `struct obs_hardware_info`.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct ObsHardwareInfo {
    pub physical_cores: u32,
    pub logical_cores: u32,
    pub ram_mb: u64,
    pub monitor_cx: u32,
    pub monitor_cy: u32,
    pub nvenc: bool,
    pub qsv: bool,
    pub amf: bool,
    pub apple: bool,
}

/// `struct obs_hardware_recommendation`.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct ObsHardwareRecommendation {
    pub tier: c_int,
    pub encoder: c_int,
    pub x264_preset: c_int,
    pub base_cx: u32,
    pub base_cy: u32,
    pub output_cx: u32,
    pub output_cy: u32,
    pub fps: u32,
    pub video_bitrate: u32,
    pub low_spec: bool,
}

/// `struct obs_drop_counters`.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct ObsDropCounters {
    pub render_total: u64,
    pub render_lagged: u64,
    pub encode_total: u64,
    pub encode_skipped: u64,
    pub network_total: u64,
    pub network_dropped: u64,
}

impl From<&ObsHardwareInfo> for Hardware {
    fn from(i: &ObsHardwareInfo) -> Self {
        Self {
            physical_cores: i.physical_cores,
            logical_cores: i.logical_cores,
            ram_mb: i.ram_mb,
            monitor_cx: i.monitor_cx,
            monitor_cy: i.monitor_cy,
            nvenc: i.nvenc,
            qsv: i.qsv,
            amf: i.amf,
            apple: i.apple,
        }
    }
}

impl From<Recommendation> for ObsHardwareRecommendation {
    fn from(r: Recommendation) -> Self {
        Self {
            tier: match r.tier {
                Tier::Low => OBS_HARDWARE_TIER_LOW,
                Tier::Mid => OBS_HARDWARE_TIER_MID,
                Tier::High => OBS_HARDWARE_TIER_HIGH,
            },
            encoder: match r.encoder {
                Encoder::X264 => OBS_HARDWARE_ENCODER_X264,
                Encoder::Nvenc => OBS_HARDWARE_ENCODER_NVENC,
                Encoder::Qsv => OBS_HARDWARE_ENCODER_QSV,
                Encoder::Amf => OBS_HARDWARE_ENCODER_AMF,
                Encoder::Apple => OBS_HARDWARE_ENCODER_APPLE,
            },
            x264_preset: match r.x264_preset {
                X264Preset::Veryfast => OBS_X264_PRESET_VERYFAST,
                X264Preset::Superfast => OBS_X264_PRESET_SUPERFAST,
                X264Preset::Ultrafast => OBS_X264_PRESET_ULTRAFAST,
            },
            base_cx: r.base_cx,
            base_cy: r.base_cy,
            output_cx: r.output_cx,
            output_cy: r.output_cy,
            fps: r.fps,
            video_bitrate: r.video_bitrate,
            low_spec: r.low_spec,
        }
    }
}

impl From<&ObsDropCounters> for DropCounters {
    fn from(c: &ObsDropCounters) -> Self {
        Self {
            render_total: c.render_total,
            render_lagged: c.render_lagged,
            encode_total: c.encode_total,
            encode_skipped: c.encode_skipped,
            network_total: c.network_total,
            network_dropped: c.network_dropped,
        }
    }
}

/// [`crate::recommend`]. Null `info` or `out` does nothing.
///
/// # Safety
/// Each pointer is null or valid for its access.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_hardware_recommend(
    info: *const ObsHardwareInfo,
    out: *mut ObsHardwareRecommendation,
) {
    // SAFETY: null or valid, as the caller promises.
    let (Some(info), Some(out)) = (unsafe { info.as_ref() }, unsafe { out.as_mut() }) else {
        return;
    };
    *out = crate::recommend(&Hardware::from(info)).into();
}

/// A new [`DropMonitor`]; free it with [`obs_drop_monitor_destroy`].
#[unsafe(no_mangle)]
pub extern "C" fn obs_drop_monitor_create() -> *mut DropMonitor {
    Box::into_raw(Box::new(DropMonitor::new()))
}

/// [`DropMonitor::sample`]: an `OBS_DROP_CAUSE_*`. Null pointers give NONE.
///
/// # Safety
/// `monitor` is null or from [`obs_drop_monitor_create`] and not destroyed;
/// `counters` is null or valid.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_drop_monitor_sample(
    monitor: *mut DropMonitor,
    counters: *const ObsDropCounters,
) -> c_int {
    // SAFETY: null or valid, as the caller promises.
    let (Some(monitor), Some(counters)) =
        (unsafe { monitor.as_mut() }, unsafe { counters.as_ref() })
    else {
        return OBS_DROP_CAUSE_NONE;
    };
    match monitor.sample(&DropCounters::from(counters)) {
        None => OBS_DROP_CAUSE_NONE,
        Some(DropCause::Rendering) => OBS_DROP_CAUSE_RENDERING,
        Some(DropCause::Encoding) => OBS_DROP_CAUSE_ENCODING,
        Some(DropCause::Network) => OBS_DROP_CAUSE_NETWORK,
    }
}

/// [`DropMonitor::percent`]; 0 for null.
///
/// # Safety
/// `monitor` is null or from [`obs_drop_monitor_create`] and not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_drop_monitor_percent(monitor: *const DropMonitor) -> f64 {
    // SAFETY: null or valid, as the caller promises.
    unsafe { monitor.as_ref() }.map_or(0.0, DropMonitor::percent)
}

/// Frees a monitor from [`obs_drop_monitor_create`]; null is ignored.
///
/// # Safety
/// `monitor` is null or from [`obs_drop_monitor_create`], destroyed once.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_drop_monitor_destroy(monitor: *mut DropMonitor) {
    if !monitor.is_null() {
        // SAFETY: from Box::into_raw in obs_drop_monitor_create, freed once.
        drop(unsafe { Box::from_raw(monitor) });
    }
}

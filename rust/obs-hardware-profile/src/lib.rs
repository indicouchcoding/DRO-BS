//! DROBS on weak PCs: which tier a PC is, which encoder it should use, the
//! output settings it can hold, and when to warn that frames are dropping.
//!
//! Pure decisions, no I/O: the frontend detects the hardware
//! (`frontend/utility/HardwareProfile.cpp.hpp`) and samples libobs' frame
//! counters; this crate decides. The C ABI is in [`ffi`].

pub mod ffi;

mod drops;

pub use drops::{DropCause, DropCounters, DropMonitor};

/// What the frontend detected.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Hardware {
    pub physical_cores: u32,
    pub logical_cores: u32,
    pub ram_mb: u64,
    /// The primary monitor in pixels; 0x0 when unknown.
    pub monitor_cx: u32,
    pub monitor_cy: u32,
    /// The hardware H.264 encoders this build can open.
    pub nvenc: bool,
    pub qsv: bool,
    pub amf: bool,
    pub apple: bool,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Tier {
    /// Few threads or little memory: low-spec mode, 720p30 or less.
    #[default]
    Low,
    Mid,
    High,
}

/// The Simple output encoder.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Encoder {
    Nvenc,
    Qsv,
    Amf,
    Apple,
    #[default]
    X264,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum X264Preset {
    Ultrafast,
    Superfast,
    #[default]
    Veryfast,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Recommendation {
    pub tier: Tier,
    pub encoder: Encoder,
    /// Used when `encoder` is x264.
    pub x264_preset: X264Preset,
    pub base_cx: u32,
    pub base_cy: u32,
    pub output_cx: u32,
    pub output_cy: u32,
    pub fps: u32,
    /// Kbps.
    pub video_bitrate: u32,
    pub low_spec: bool,
}

/// The output size for a `base` canvas at `target_height` lines: never
/// larger than the canvas, same shape, even width and height.
#[must_use]
pub fn scaled_output(base_cx: u32, base_cy: u32, target_height: u32) -> (u32, u32) {
    let _ = target_height;
    (base_cx, base_cy)
}

/// The settings `hw` should start from.
#[must_use]
pub fn recommend(hw: &Hardware) -> Recommendation {
    let _ = hw;
    Recommendation::default()
}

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

/// Less memory than this is the low tier (a 4 GB PC; 8 GB ones report ~8 GB).
const LOW_RAM_MB: u64 = 6 * 1024;
/// Less memory than this, or fewer threads than [`HIGH_THREADS`], is at most mid tier.
const HIGH_RAM_MB: u64 = 12 * 1024;
/// At most this many threads is the low tier (a 4-thread CPU also runs the game).
const LOW_THREADS: u32 = 4;
const HIGH_THREADS: u32 = 8;
/// The canvas when the monitor is unknown.
const DEFAULT_BASE: (u32, u32) = (1920, 1080);

impl Hardware {
    fn hardware_encoder(&self) -> bool {
        self.nvenc || self.qsv || self.amf || self.apple
    }
}

/// The tier of `hw`. A PC without a hardware encoder is at most mid: x264
/// competes with the game for the CPU.
#[must_use]
pub fn classify(hw: &Hardware) -> Tier {
    if hw.ram_mb < LOW_RAM_MB || hw.logical_cores <= LOW_THREADS {
        Tier::Low
    } else if !hw.hardware_encoder() || hw.logical_cores < HIGH_THREADS || hw.ram_mb < HIGH_RAM_MB {
        Tier::Mid
    } else {
        Tier::High
    }
}

/// The encoder for `hw`: a hardware one when there is one (NVENC, Quick
/// Sync, AMF, Apple, the Auto-Configuration Wizard's order), else x264.
#[must_use]
pub fn pick_encoder(hw: &Hardware) -> Encoder {
    if hw.nvenc {
        Encoder::Nvenc
    } else if hw.qsv {
        Encoder::Qsv
    } else if hw.amf {
        Encoder::Amf
    } else if hw.apple {
        Encoder::Apple
    } else {
        Encoder::X264
    }
}

/// The x264 preset for a CPU with `physical_cores`: fewer cores, faster preset.
#[must_use]
pub fn x264_preset(physical_cores: u32) -> X264Preset {
    match physical_cores {
        0..=2 => X264Preset::Ultrafast,
        3..=4 => X264Preset::Superfast,
        _ => X264Preset::Veryfast,
    }
}

/// The output size for a `base` canvas at `target_height` lines: never
/// larger than the canvas, same shape, even width and height.
#[must_use]
pub fn scaled_output(base_cx: u32, base_cy: u32, target_height: u32) -> (u32, u32) {
    if base_cx == 0 || base_cy == 0 {
        return scaled_output(DEFAULT_BASE.0, DEFAULT_BASE.1, target_height);
    }
    let height = target_height.min(base_cy) & !1;
    let width = (u64::from(base_cx) * u64::from(height) + u64::from(base_cy))
        / (2 * u64::from(base_cy))
        * 2;
    (u32::try_from(width).unwrap_or(base_cx) & !1, height)
}

/// A video bitrate, in Kbps, for `height` lines at `fps`.
fn bitrate(height: u32, fps: u32) -> u32 {
    match (height, fps > 30) {
        (0..=480, _) => 1500,
        (481..=720, false) => 3000,
        (481..=720, true) | (_, false) => 4500,
        (_, true) => 6000,
    }
}

/// The settings `hw` should start from.
#[must_use]
pub fn recommend(hw: &Hardware) -> Recommendation {
    let tier = classify(hw);
    let encoder = pick_encoder(hw);
    let preset = x264_preset(hw.physical_cores);
    let (height, fps) = match (tier, encoder) {
        (Tier::Low, Encoder::X264) if preset == X264Preset::Ultrafast => (480, 30),
        (Tier::Low, _) | (Tier::Mid, Encoder::X264) => (720, 30),
        (Tier::Mid, _) => (720, 60),
        (Tier::High, _) => (1080, 60),
    };
    let (base_cx, base_cy) = if hw.monitor_cx == 0 || hw.monitor_cy == 0 {
        DEFAULT_BASE
    } else {
        (hw.monitor_cx, hw.monitor_cy)
    };
    let (output_cx, output_cy) = scaled_output(base_cx, base_cy, height);
    Recommendation {
        tier,
        encoder,
        x264_preset: preset,
        base_cx,
        base_cy,
        output_cx,
        output_cy,
        fps,
        video_bitrate: bitrate(output_cy, fps),
        low_spec: tier == Tier::Low,
    }
}

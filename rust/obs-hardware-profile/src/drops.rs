//! The live dropped-frames warning.

/// libobs' cumulative frame counters, sampled about once a second.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct DropCounters {
    /// obs_get_total_frames / obs_get_lagged_frames ("rendering lag").
    pub render_total: u64,
    pub render_lagged: u64,
    /// obs_get_video_frame_counts ("encoding lag").
    pub encode_total: u64,
    pub encode_skipped: u64,
    /// The stream output's total and dropped frames ("network"); 0 when not streaming.
    pub network_total: u64,
    pub network_dropped: u64,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DropCause {
    Rendering,
    Encoding,
    Network,
}

/// Raises a warning when one cause drops enough frames over the last few
/// seconds, and lowers it once they age out.
#[derive(Debug, Default)]
pub struct DropMonitor {}

impl DropMonitor {
    #[must_use]
    pub fn new() -> Self {
        Self::default()
    }

    /// Add a sample; returns the cause being warned about, if any.
    pub fn sample(&mut self, counters: &DropCounters) -> Option<DropCause> {
        let _ = counters;
        None
    }

    /// The share of frames, in percent, the warned cause dropped over the window.
    #[must_use]
    pub fn percent(&self) -> f64 {
        0.0
    }
}

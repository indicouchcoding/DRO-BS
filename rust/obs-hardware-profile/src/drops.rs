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

/// Samples kept: ten seconds of one-second deltas.
const WINDOW: usize = 11;
/// A cause warns once it drops this many frames in the window ...
const MIN_FRAMES: u64 = 6;
/// ... and at least 1% of its frames,
const RAISE_PER_10K: u64 = 100;
/// and stays up until it drops less than 0.25% (no flicker).
const CLEAR_PER_10K: u64 = 25;

/// Raises a warning when one cause drops enough frames over the last ten
/// seconds, and lowers it once they age out.
#[derive(Debug, Default)]
pub struct DropMonitor {
    window: std::collections::VecDeque<DropCounters>,
    raised: Option<DropCause>,
    percent: f64,
}

/// A cause's (dropped, total) frames between two samples.
fn delta(cause: DropCause, from: &DropCounters, to: &DropCounters) -> (u64, u64) {
    let pick = |c: &DropCounters| match cause {
        DropCause::Rendering => (c.render_lagged, c.render_total),
        DropCause::Encoding => (c.encode_skipped, c.encode_total),
        DropCause::Network => (c.network_dropped, c.network_total),
    };
    let ((d0, t0), (d1, t1)) = (pick(from), pick(to));
    (d1.saturating_sub(d0), t1.saturating_sub(t0))
}

/// Whether a counter went backwards: a new output, or a rescaling encoder's mix went away.
fn went_back(from: &DropCounters, to: &DropCounters) -> bool {
    to.render_total < from.render_total
        || to.render_lagged < from.render_lagged
        || to.encode_total < from.encode_total
        || to.encode_skipped < from.encode_skipped
        || to.network_total < from.network_total
        || to.network_dropped < from.network_dropped
}

fn above(dropped: u64, total: u64, per_10k: u64) -> bool {
    total > 0 && dropped > 0 && dropped.saturating_mul(10_000) >= total.saturating_mul(per_10k)
}

#[expect(
    clippy::cast_precision_loss,
    reason = "frame counts are far below 2^52"
)]
fn percent(dropped: u64, total: u64) -> f64 {
    if total == 0 {
        0.0
    } else {
        dropped as f64 * 100.0 / total as f64
    }
}

impl DropMonitor {
    #[must_use]
    pub fn new() -> Self {
        Self::default()
    }

    /// Add a sample; returns the cause being warned about, if any.
    pub fn sample(&mut self, counters: &DropCounters) -> Option<DropCause> {
        if self
            .window
            .back()
            .is_some_and(|last| went_back(last, counters))
        {
            self.window.clear();
            self.raised = None;
            self.percent = 0.0;
        }
        self.window.push_back(*counters);
        while self.window.len() > WINDOW {
            self.window.pop_front();
        }
        let (Some(first), Some(last)) = (self.window.front(), self.window.back()) else {
            return None;
        };

        // The worst cause over the raise threshold; ties go to the first.
        let mut worst: Option<(DropCause, f64)> = None;
        for cause in [
            DropCause::Rendering,
            DropCause::Encoding,
            DropCause::Network,
        ] {
            let (dropped, total) = delta(cause, first, last);
            if dropped >= MIN_FRAMES && above(dropped, total, RAISE_PER_10K) {
                let p = percent(dropped, total);
                if worst.is_none_or(|(_, w)| p > w) {
                    worst = Some((cause, p));
                }
            }
        }

        let kept = self.raised.and_then(|cause| {
            let (dropped, total) = delta(cause, first, last);
            above(dropped, total, CLEAR_PER_10K).then(|| (cause, percent(dropped, total)))
        });
        match worst.or(kept) {
            Some((cause, p)) => {
                self.raised = Some(cause);
                self.percent = p;
            }
            None => {
                self.raised = None;
                self.percent = 0.0;
            }
        }
        self.raised
    }

    /// The share of frames, in percent, the warned cause dropped over the window.
    #[must_use]
    pub fn percent(&self) -> f64 {
        self.percent
    }
}

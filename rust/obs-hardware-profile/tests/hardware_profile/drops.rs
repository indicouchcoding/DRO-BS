//! The live dropped-frames warning.

use obs_hardware_profile::{DropCause, DropCounters, DropMonitor};

/// Feed `seconds` one-second samples at 60 fps, adding `lag`, `skip` and
/// `drop` frames each second; returns the last state.
fn run(
    m: &mut DropMonitor,
    c: &mut DropCounters,
    seconds: u32,
    lag: u64,
    skip: u64,
    drop: u64,
    net: bool,
) -> Option<DropCause> {
    let mut state = None;
    for _ in 0..seconds {
        c.render_total += 60;
        c.render_lagged += lag;
        c.encode_total += 60;
        c.encode_skipped += skip;
        if net {
            c.network_total += 60;
            c.network_dropped += drop;
        }
        state = m.sample(c);
    }
    state
}

#[test]
fn quiet_output_never_warns() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(run(&mut m, &mut c, 30, 0, 0, 0, true), None);
}

/// One stray frame (a scene switch) is not a warning.
#[test]
fn a_few_frames_do_not_warn() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    run(&mut m, &mut c, 5, 0, 0, 0, true);
    assert_eq!(run(&mut m, &mut c, 1, 3, 0, 0, true), None);
    assert_eq!(run(&mut m, &mut c, 10, 0, 0, 0, true), None);
}

#[test]
fn encoder_overload_warns_and_clears() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    run(&mut m, &mut c, 3, 0, 0, 0, false);
    assert_eq!(
        run(&mut m, &mut c, 3, 0, 6, 0, false),
        Some(DropCause::Encoding)
    );
    assert!(m.percent() >= 1.0);
    // Stays up while the window still holds the drops (no flicker) ...
    assert_eq!(
        run(&mut m, &mut c, 3, 0, 0, 0, false),
        Some(DropCause::Encoding)
    );
    // ... and clears once they age out.
    assert_eq!(run(&mut m, &mut c, 15, 0, 0, 0, false), None);
}

#[test]
fn rendering_lag_warns() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(
        run(&mut m, &mut c, 5, 10, 0, 0, false),
        Some(DropCause::Rendering)
    );
}

#[test]
fn network_drops_warn() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(
        run(&mut m, &mut c, 5, 0, 0, 12, true),
        Some(DropCause::Network)
    );
}

/// The worst cause wins; on a tie rendering, then encoding, then network.
#[test]
fn worst_cause_wins() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(
        run(&mut m, &mut c, 5, 2, 20, 4, true),
        Some(DropCause::Encoding)
    );
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(
        run(&mut m, &mut c, 5, 6, 6, 6, true),
        Some(DropCause::Rendering)
    );
}

/// A new output starts its counters at zero: no huge negative delta, no warning.
#[test]
fn counter_reset_starts_over() {
    let mut m = DropMonitor::new();
    let mut c = DropCounters::default();
    assert_eq!(
        run(&mut m, &mut c, 5, 0, 0, 20, true),
        Some(DropCause::Network)
    );
    c.network_total = 0;
    c.network_dropped = 0;
    assert_eq!(m.sample(&c), None);
    assert_eq!(run(&mut m, &mut c, 5, 0, 0, 0, true), None);
}

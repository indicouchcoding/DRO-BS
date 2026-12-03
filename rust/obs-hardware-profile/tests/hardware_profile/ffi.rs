//! The C ABI the frontend calls (frontend/utility/obs-hardware-profile.h).

use obs_hardware_profile::ffi::{
    OBS_DROP_CAUSE_ENCODING, OBS_DROP_CAUSE_NONE, OBS_HARDWARE_ENCODER_NVENC,
    OBS_HARDWARE_ENCODER_X264, OBS_HARDWARE_TIER_HIGH, OBS_HARDWARE_TIER_LOW,
    OBS_X264_PRESET_ULTRAFAST, ObsDropCounters, ObsHardwareInfo, ObsHardwareRecommendation,
    obs_drop_monitor_create, obs_drop_monitor_destroy, obs_drop_monitor_percent,
    obs_drop_monitor_sample, obs_hardware_recommend,
};

fn recommend(info: &ObsHardwareInfo) -> ObsHardwareRecommendation {
    let mut out = ObsHardwareRecommendation::default();
    // SAFETY: both point at live locals.
    unsafe { obs_hardware_recommend(info, &mut out) };
    out
}

#[test]
fn recommend_round_trip() {
    let r = recommend(&ObsHardwareInfo {
        physical_cores: 6,
        logical_cores: 12,
        ram_mb: 65_536,
        monitor_cx: 2560,
        monitor_cy: 1440,
        nvenc: true,
        ..ObsHardwareInfo::default()
    });
    assert_eq!(r.tier, OBS_HARDWARE_TIER_HIGH);
    assert_eq!(r.encoder, OBS_HARDWARE_ENCODER_NVENC);
    assert_eq!(
        (r.base_cx, r.base_cy, r.output_cx, r.output_cy, r.fps),
        (2560, 1440, 1920, 1080, 60)
    );
    assert!(!r.low_spec);

    let r = recommend(&ObsHardwareInfo {
        physical_cores: 2,
        logical_cores: 2,
        ram_mb: 4096,
        ..ObsHardwareInfo::default()
    });
    assert_eq!(r.tier, OBS_HARDWARE_TIER_LOW);
    assert_eq!(r.encoder, OBS_HARDWARE_ENCODER_X264);
    assert_eq!(r.x264_preset, OBS_X264_PRESET_ULTRAFAST);
    assert!(r.low_spec);
}

#[test]
fn null_pointers_are_ignored() {
    let mut out = ObsHardwareRecommendation::default();
    // SAFETY: null is documented as ignored.
    unsafe {
        obs_hardware_recommend(std::ptr::null(), &mut out);
        obs_hardware_recommend(&ObsHardwareInfo::default(), std::ptr::null_mut());
        assert_eq!(
            obs_drop_monitor_sample(std::ptr::null_mut(), std::ptr::null()),
            OBS_DROP_CAUSE_NONE
        );
        assert!(obs_drop_monitor_percent(std::ptr::null()).abs() < f64::EPSILON);
        obs_drop_monitor_destroy(std::ptr::null_mut());
    }
}

#[test]
fn drop_monitor_round_trip() {
    let m = obs_drop_monitor_create();
    assert!(!m.is_null());
    let mut c = ObsDropCounters::default();
    let mut state = OBS_DROP_CAUSE_NONE;
    for _ in 0..5 {
        c.encode_total += 60;
        c.encode_skipped += 10;
        // SAFETY: from obs_drop_monitor_create, and a live local.
        state = unsafe { obs_drop_monitor_sample(m, &c) };
    }
    assert_eq!(state, OBS_DROP_CAUSE_ENCODING);
    // SAFETY: as above.
    let percent = unsafe { obs_drop_monitor_percent(m) };
    assert!(percent > 10.0, "{percent}");
    // SAFETY: from obs_drop_monitor_create, destroyed once.
    unsafe { obs_drop_monitor_destroy(m) };
}

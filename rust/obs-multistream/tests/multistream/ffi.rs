//! The C ABI the frontend calls (frontend/utility/obs-multistream.h).

use std::ffi::{CStr, CString, c_char};

use obs_multistream::ffi::{
    OBS_MULTISTREAM_KICK, OBS_MULTISTREAM_OK, OBS_MULTISTREAM_PLATFORM_COUNT,
    OBS_MULTISTREAM_PROBLEM_BAD_SCHEME, OBS_MULTISTREAM_PROBLEM_EMPTY_KEY, OBS_MULTISTREAM_TWITCH,
    obs_multistream_check, obs_multistream_detect_platform, obs_multistream_platform_name,
    obs_multistream_platform_server, obs_multistream_same, obs_multistream_upload_kbps,
};

fn s(p: *const c_char) -> String {
    assert!(!p.is_null());
    // SAFETY: the crate returns static NUL-terminated strings.
    unsafe { CStr::from_ptr(p) }.to_str().unwrap().to_owned()
}

#[test]
fn presets_round_trip() {
    assert_eq!(OBS_MULTISTREAM_PLATFORM_COUNT, 5);
    assert_eq!(
        s(obs_multistream_platform_name(OBS_MULTISTREAM_TWITCH)),
        "Twitch"
    );
    assert_eq!(
        s(obs_multistream_platform_server(OBS_MULTISTREAM_TWITCH)),
        "rtmp://live.twitch.tv/app"
    );
    assert_eq!(s(obs_multistream_platform_server(-1)), "");
    assert_eq!(s(obs_multistream_platform_name(-1)), "Custom");

    let kick =
        CString::new("rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/").unwrap();
    // SAFETY: a live C string; null is allowed too.
    unsafe {
        assert_eq!(
            obs_multistream_detect_platform(kick.as_ptr()),
            OBS_MULTISTREAM_KICK
        );
        assert_eq!(obs_multistream_detect_platform(std::ptr::null()), 0);
    }
}

#[test]
fn check_and_same_round_trip() {
    let server = CString::new("rtmp://live.twitch.tv/app").unwrap();
    let http = CString::new("http://x/app").unwrap();
    let key = CString::new("live_1").unwrap();
    let empty = CString::new("").unwrap();
    // SAFETY: live C strings; null reads as empty.
    unsafe {
        assert_eq!(
            obs_multistream_check(server.as_ptr(), key.as_ptr()),
            OBS_MULTISTREAM_OK
        );
        assert_eq!(
            obs_multistream_check(http.as_ptr(), key.as_ptr()),
            OBS_MULTISTREAM_PROBLEM_BAD_SCHEME
        );
        assert_eq!(
            obs_multistream_check(server.as_ptr(), empty.as_ptr()),
            OBS_MULTISTREAM_PROBLEM_EMPTY_KEY
        );
        assert_eq!(
            obs_multistream_check(server.as_ptr(), std::ptr::null()),
            OBS_MULTISTREAM_PROBLEM_EMPTY_KEY
        );
        assert!(obs_multistream_same(
            server.as_ptr(),
            key.as_ptr(),
            server.as_ptr(),
            key.as_ptr()
        ));
        assert!(!obs_multistream_same(
            server.as_ptr(),
            key.as_ptr(),
            server.as_ptr(),
            empty.as_ptr()
        ));
    }
    assert_eq!(obs_multistream_upload_kbps(6000, 160, 3), 20_328);
}

#[test]
fn test_key_round_trip() {
    use obs_multistream::ffi::{obs_multistream_string_free, obs_multistream_test_key};
    let twitch = CString::new("Twitch").unwrap();
    let key = CString::new("live_1").unwrap();
    // SAFETY: live C strings; null reads as empty; the result is freed once.
    unsafe {
        let out = obs_multistream_test_key(twitch.as_ptr(), std::ptr::null(), key.as_ptr());
        assert_eq!(s(out), "live_1?bandwidthtest=true");
        obs_multistream_string_free(out);
        assert!(
            obs_multistream_test_key(std::ptr::null(), std::ptr::null(), key.as_ptr()).is_null()
        );
        obs_multistream_string_free(std::ptr::null_mut());
    }
}

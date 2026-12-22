//! C ABI for the frontend, declared in `frontend/utility/obs-multistream.h`.
//! It converts types and calls the safe core; there is no logic here.

use std::ffi::{CStr, CString, c_char, c_int};

use crate::{Platform, Problem};

pub const OBS_MULTISTREAM_CUSTOM: c_int = 0;
pub const OBS_MULTISTREAM_TWITCH: c_int = 1;
pub const OBS_MULTISTREAM_YOUTUBE: c_int = 2;
pub const OBS_MULTISTREAM_KICK: c_int = 3;
pub const OBS_MULTISTREAM_FACEBOOK: c_int = 4;
pub const OBS_MULTISTREAM_PLATFORM_COUNT: c_int = 5;

pub const OBS_MULTISTREAM_OK: c_int = 0;
pub const OBS_MULTISTREAM_PROBLEM_EMPTY_SERVER: c_int = 1;
pub const OBS_MULTISTREAM_PROBLEM_BAD_SCHEME: c_int = 2;
pub const OBS_MULTISTREAM_PROBLEM_NO_HOST: c_int = 3;
pub const OBS_MULTISTREAM_PROBLEM_SERVER_HAS_SPACE: c_int = 4;
pub const OBS_MULTISTREAM_PROBLEM_EMPTY_KEY: c_int = 5;
pub const OBS_MULTISTREAM_PROBLEM_KEY_HAS_SPACE: c_int = 6;

/// A C string as UTF-8 text; null or invalid UTF-8 reads as empty.
///
/// # Safety
/// `p` is null or a NUL-terminated string that outlives the call.
unsafe fn text<'a>(p: *const c_char) -> &'a str {
    if p.is_null() {
        return "";
    }
    // SAFETY: the caller's contract.
    unsafe { CStr::from_ptr(p) }.to_str().unwrap_or("")
}

fn problem_code(p: Problem) -> c_int {
    match p {
        Problem::None => OBS_MULTISTREAM_OK,
        Problem::EmptyServer => OBS_MULTISTREAM_PROBLEM_EMPTY_SERVER,
        Problem::BadScheme => OBS_MULTISTREAM_PROBLEM_BAD_SCHEME,
        Problem::NoHost => OBS_MULTISTREAM_PROBLEM_NO_HOST,
        Problem::ServerHasSpace => OBS_MULTISTREAM_PROBLEM_SERVER_HAS_SPACE,
        Problem::EmptyKey => OBS_MULTISTREAM_PROBLEM_EMPTY_KEY,
        Problem::KeyHasSpace => OBS_MULTISTREAM_PROBLEM_KEY_HAS_SPACE,
    }
}

/// A static C string with the platform's name ("Custom" when unknown).
#[unsafe(no_mangle)]
pub extern "C" fn obs_multistream_platform_name(platform: c_int) -> *const c_char {
    static_c(names(), Platform::from_index(platform))
}

/// A static C string with the platform's preset server ("" for Custom).
#[unsafe(no_mangle)]
pub extern "C" fn obs_multistream_platform_server(platform: c_int) -> *const c_char {
    static_c(servers(), Platform::from_index(platform))
}

/// # Safety
/// `server` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_multistream_detect_platform(server: *const c_char) -> c_int {
    // SAFETY: the caller's contract.
    Platform::detect(unsafe { text(server) }).index()
}

/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_multistream_check(server: *const c_char, key: *const c_char) -> c_int {
    // SAFETY: the caller's contract.
    problem_code(crate::check_destination(unsafe { text(server) }, unsafe {
        text(key)
    }))
}

/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_multistream_same(
    a_server: *const c_char,
    a_key: *const c_char,
    b_server: *const c_char,
    b_key: *const c_char,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { crate::same_destination(text(a_server), text(a_key), text(b_server), text(b_key)) }
}

#[unsafe(no_mangle)]
pub extern "C" fn obs_multistream_upload_kbps(
    video_kbps: u32,
    audio_kbps: u32,
    outputs: u32,
) -> u32 {
    crate::upload_kbps(video_kbps, audio_kbps, outputs)
}

/// The key for Twitch's bandwidth test, or null when this service has none
/// (see [`crate::test_stream_key`]). Free with `obs_multistream_string_free`.
///
/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_multistream_test_key(
    service: *const c_char,
    server: *const c_char,
    key: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { crate::test_stream_key(text(service), text(server), text(key)) }
        .and_then(|k| CString::new(k).ok())
        .map_or(std::ptr::null_mut(), CString::into_raw)
}

/// # Safety
/// `s` is null or came from this crate and was not freed yet.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_multistream_string_free(s: *mut c_char) {
    if !s.is_null() {
        // SAFETY: the caller's contract: it came from CString::into_raw.
        drop(unsafe { CString::from_raw(s) });
    }
}

/// The platforms' names and servers as NUL-terminated statics, in
/// [`Platform::ALL`] order.
fn names() -> &'static [&'static CStr; 5] {
    static NAMES: [&CStr; 5] = [c"Custom", c"Twitch", c"YouTube", c"Kick", c"Facebook"];
    &NAMES
}

fn servers() -> &'static [&'static CStr; 5] {
    static SERVERS: [&CStr; 5] = [
        c"",
        c"rtmp://live.twitch.tv/app",
        c"rtmps://a.rtmps.youtube.com:443/live2",
        c"rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/",
        c"rtmps://rtmp-api.facebook.com:443/rtmp/",
    ];
    &SERVERS
}

fn static_c(table: &'static [&'static CStr; 5], p: Platform) -> *const c_char {
    let i = usize::try_from(p.index()).unwrap_or(0);
    table.get(i).copied().unwrap_or(c"").as_ptr()
}

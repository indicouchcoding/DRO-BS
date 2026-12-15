//! C ABI for the frontend, declared in `frontend/utility/obs-chat.h`. It
//! converts types and calls the safe core; there is no logic here.

use std::ffi::{CStr, CString, c_char, c_int};

use crate::{ChatEvent, EventKind, Segment};

pub const OBS_CHAT_EVENT_OTHER: c_int = 0;
pub const OBS_CHAT_EVENT_PING: c_int = 1;
pub const OBS_CHAT_EVENT_RECONNECT: c_int = 2;
pub const OBS_CHAT_EVENT_JOINED: c_int = 3;
pub const OBS_CHAT_EVENT_MESSAGE: c_int = 4;
pub const OBS_CHAT_EVENT_SUB: c_int = 5;
pub const OBS_CHAT_EVENT_GIFT: c_int = 6;
pub const OBS_CHAT_EVENT_GIFT_BOMB: c_int = 7;
pub const OBS_CHAT_EVENT_RAID: c_int = 8;
pub const OBS_CHAT_EVENT_NOTICE: c_int = 9;
pub const OBS_CHAT_EVENT_CLEAR_USER: c_int = 10;
pub const OBS_CHAT_EVENT_CLEAR_ALL: c_int = 11;
pub const OBS_CHAT_EVENT_DELETE: c_int = 12;

pub const OBS_CHAT_FIELD_ID: c_int = 0;
pub const OBS_CHAT_FIELD_LOGIN: c_int = 1;
pub const OBS_CHAT_FIELD_DISPLAY: c_int = 2;
pub const OBS_CHAT_FIELD_COLOR: c_int = 3;
pub const OBS_CHAT_FIELD_TEXT: c_int = 4;
pub const OBS_CHAT_FIELD_SYSTEM_TEXT: c_int = 5;
pub const OBS_CHAT_FIELD_BADGES: c_int = 6;
pub const OBS_CHAT_FIELD_PLAN: c_int = 7;
pub const OBS_CHAT_FIELD_RECIPIENT: c_int = 8;

pub const OBS_CHAT_NUMBER_BITS: c_int = 0;
pub const OBS_CHAT_NUMBER_MONTHS: c_int = 1;
pub const OBS_CHAT_NUMBER_COUNT: c_int = 2;
pub const OBS_CHAT_NUMBER_ACTION: c_int = 3;

pub const OBS_CHAT_SEGMENT_TEXT: c_int = 0;
pub const OBS_CHAT_SEGMENT_EMOTE: c_int = 1;

/// `struct obs_chat_event`: the parsed event with its strings as C strings.
pub struct ObsChatEvent {
    kind: c_int,
    strings: Vec<CString>,
    numbers: [u64; 4],
    /// (OBS_CHAT_SEGMENT_*, text or emote id).
    segments: Vec<(c_int, CString)>,
}

fn c(s: &str) -> CString {
    // Interior NULs cannot come from IRC; drop them if they do.
    CString::new(s.replace('\0', "")).unwrap_or_default()
}

fn kind_code(k: EventKind) -> c_int {
    match k {
        EventKind::Other => OBS_CHAT_EVENT_OTHER,
        EventKind::Ping => OBS_CHAT_EVENT_PING,
        EventKind::Reconnect => OBS_CHAT_EVENT_RECONNECT,
        EventKind::Joined => OBS_CHAT_EVENT_JOINED,
        EventKind::Message => OBS_CHAT_EVENT_MESSAGE,
        EventKind::Sub => OBS_CHAT_EVENT_SUB,
        EventKind::Gift => OBS_CHAT_EVENT_GIFT,
        EventKind::GiftBomb => OBS_CHAT_EVENT_GIFT_BOMB,
        EventKind::Raid => OBS_CHAT_EVENT_RAID,
        EventKind::Notice => OBS_CHAT_EVENT_NOTICE,
        EventKind::ClearUser => OBS_CHAT_EVENT_CLEAR_USER,
        EventKind::ClearAll => OBS_CHAT_EVENT_CLEAR_ALL,
        EventKind::Delete => OBS_CHAT_EVENT_DELETE,
    }
}

impl From<ChatEvent> for ObsChatEvent {
    fn from(e: ChatEvent) -> Self {
        let segments = crate::segments(&e.text, &e.emotes)
            .into_iter()
            .map(|s| match s {
                Segment::Text(t) => (OBS_CHAT_SEGMENT_TEXT, c(&t)),
                Segment::Emote { id, .. } => (OBS_CHAT_SEGMENT_EMOTE, c(&id)),
            })
            .collect();
        Self {
            kind: kind_code(e.kind),
            strings: vec![
                c(&e.id),
                c(&e.login),
                c(&e.display),
                c(&e.color),
                c(&e.text),
                c(&e.system_text),
                c(&e.badges.join(",")),
                c(&e.plan),
                c(&e.recipient),
            ],
            numbers: [e.bits, e.months, e.count, u64::from(e.action)],
            segments,
        }
    }
}

/// # Safety
/// `p` is null or a NUL-terminated string that outlives the call.
unsafe fn text<'a>(p: *const c_char) -> Option<&'a str> {
    if p.is_null() {
        return None;
    }
    // SAFETY: the caller's contract.
    unsafe { CStr::from_ptr(p) }.to_str().ok()
}

/// Parses one Twitch IRC line; NULL for a NULL or non-UTF-8 line. Free the
/// event with `obs_chat_event_free`.
///
/// # Safety
/// `line` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_parse_twitch(line: *const c_char) -> *mut ObsChatEvent {
    // SAFETY: the caller's contract.
    match unsafe { text(line) } {
        Some(line) => Box::into_raw(Box::new(crate::parse_twitch(line).into())),
        None => std::ptr::null_mut(),
    }
}

/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_kind(event: *const ObsChatEvent) -> c_int {
    // SAFETY: the caller's contract.
    unsafe { event.as_ref() }.map_or(OBS_CHAT_EVENT_OTHER, |e| e.kind)
}

/// The OBS_CHAT_FIELD_* string, valid until the event is freed; "" for an
/// unknown field or a NULL event.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_string(
    event: *const ObsChatEvent,
    field: c_int,
) -> *const c_char {
    // SAFETY: the caller's contract.
    let e = unsafe { event.as_ref() };
    usize::try_from(field)
        .ok()
        .and_then(|i| e.and_then(|e| e.strings.get(i)))
        .map_or(c"".as_ptr(), |s| s.as_ptr())
}

/// The OBS_CHAT_NUMBER_* value; 0 for an unknown one or a NULL event.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_number(event: *const ObsChatEvent, number: c_int) -> u64 {
    // SAFETY: the caller's contract.
    let e = unsafe { event.as_ref() };
    usize::try_from(number)
        .ok()
        .and_then(|i| e.and_then(|e| e.numbers.get(i).copied()))
        .unwrap_or(0)
}

/// How many text and emote pieces the message text splits into.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_segment_count(event: *const ObsChatEvent) -> usize {
    // SAFETY: the caller's contract.
    unsafe { event.as_ref() }.map_or(0, |e| e.segments.len())
}

/// Piece `index`: its text, or for an emote its Twitch emote id, valid
/// until the event is freed; `*kind` gets OBS_CHAT_SEGMENT_*. NULL past
/// the end.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed; `kind`
/// is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_segment(
    event: *const ObsChatEvent,
    index: usize,
    kind: *mut c_int,
) -> *const c_char {
    // SAFETY: the caller's contract.
    let Some((k, s)) = (unsafe { event.as_ref() }).and_then(|e| e.segments.get(index)) else {
        return std::ptr::null();
    };
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { kind.as_mut() } {
        *out = *k;
    }
    s.as_ptr()
}

/// # Safety
/// `event` is null or from `obs_chat_parse_twitch`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_free(event: *mut ObsChatEvent) {
    if !event.is_null() {
        // SAFETY: the caller's contract: it came from Box::into_raw.
        drop(unsafe { Box::from_raw(event) });
    }
}

fn owned(s: String) -> *mut c_char {
    c(&s).into_raw()
}

/// The channel login in what the user typed (a name, #name or a channel
/// URL); NULL if it is not one. Free with `obs_chat_string_free`.
///
/// # Safety
/// `typed` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_normalize_channel(typed: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { text(typed) }
        .and_then(crate::normalize_channel)
        .map_or(std::ptr::null_mut(), owned)
}

/// The lines that log in anonymously and join `channel`; NULL for a bad
/// channel. Free with `obs_chat_string_free`.
///
/// # Safety
/// `channel` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_anonymous_login(
    channel: *const c_char,
    number: u32,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { text(channel) }
        .and_then(crate::normalize_channel)
        .map_or(std::ptr::null_mut(), |c| {
            owned(crate::anonymous_login(&c, number))
        })
}

/// # Safety
/// `s` is null or from this crate, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_string_free(s: *mut c_char) {
    if !s.is_null() {
        // SAFETY: the caller's contract: it came from CString::into_raw.
        drop(unsafe { CString::from_raw(s) });
    }
}

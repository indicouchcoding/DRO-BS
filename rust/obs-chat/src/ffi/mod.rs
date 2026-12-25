//! C ABI for the frontend, declared in `frontend/utility/obs-chat.h`. It
//! converts types and calls the safe core; there is no logic here.

use std::ffi::{CStr, CString, c_char, c_int};

use crate::emotes::{self, Catalog, Provider, Scope};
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
pub const OBS_CHAT_EVENT_ROOM_STATE: c_int = 13;

pub const OBS_CHAT_FIELD_ID: c_int = 0;
pub const OBS_CHAT_FIELD_LOGIN: c_int = 1;
pub const OBS_CHAT_FIELD_DISPLAY: c_int = 2;
pub const OBS_CHAT_FIELD_COLOR: c_int = 3;
pub const OBS_CHAT_FIELD_TEXT: c_int = 4;
pub const OBS_CHAT_FIELD_SYSTEM_TEXT: c_int = 5;
pub const OBS_CHAT_FIELD_BADGES: c_int = 6;
pub const OBS_CHAT_FIELD_PLAN: c_int = 7;
pub const OBS_CHAT_FIELD_RECIPIENT: c_int = 8;
/// Comma-separated `set/version` badges (`subscriber/12,moderator/1`).
pub const OBS_CHAT_FIELD_BADGE_VERSIONS: c_int = 9;
pub const OBS_CHAT_FIELD_ROOM_ID: c_int = 10;
pub const OBS_CHAT_FIELD_USER_ID: c_int = 11;

pub const OBS_CHAT_NUMBER_BITS: c_int = 0;
pub const OBS_CHAT_NUMBER_MONTHS: c_int = 1;
pub const OBS_CHAT_NUMBER_COUNT: c_int = 2;
pub const OBS_CHAT_NUMBER_ACTION: c_int = 3;

pub const OBS_CHAT_SEGMENT_TEXT: c_int = 0;
pub const OBS_CHAT_SEGMENT_EMOTE: c_int = 1;
/// A 7TV, BetterTTV or FrankerFaceZ emote: the segment string is its image
/// URL; `obs_chat_event_segment_name` gives its name.
pub const OBS_CHAT_SEGMENT_THIRD_PARTY: c_int = 2;

/// `obs_chat_event_segment_flags` bits.
pub const OBS_CHAT_SEGMENT_ANIMATED: u32 = 1;
pub const OBS_CHAT_SEGMENT_ZERO_WIDTH: u32 = 2;

pub const OBS_CHAT_PROVIDER_7TV: c_int = 0;
pub const OBS_CHAT_PROVIDER_BTTV: c_int = 1;
pub const OBS_CHAT_PROVIDER_FFZ: c_int = 2;
pub const OBS_CHAT_PROVIDER_TWITCH: c_int = 3;
pub const OBS_CHAT_PROVIDER_KICK: c_int = 4;

pub const OBS_CHAT_SCOPE_GLOBAL: c_int = 0;
pub const OBS_CHAT_SCOPE_CHANNEL: c_int = 1;

/// `struct obs_chat_event`: the parsed event with its strings as C strings.
pub struct ObsChatEvent {
    kind: c_int,
    strings: Vec<CString>,
    numbers: [u64; 4],
    segments: Vec<ObsSegment>,
}

/// One piece of the message text as the C side sees it.
struct ObsSegment {
    /// OBS_CHAT_SEGMENT_*.
    kind: c_int,
    /// Text, Twitch emote id, or third-party image URL.
    value: CString,
    /// The emote's name ("" for text).
    name: CString,
    /// OBS_CHAT_SEGMENT_ANIMATED | OBS_CHAT_SEGMENT_ZERO_WIDTH.
    flags: u32,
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
        EventKind::RoomState => OBS_CHAT_EVENT_ROOM_STATE,
    }
}

impl ObsChatEvent {
    fn new(e: ChatEvent, catalog: Option<&Catalog>) -> Self {
        let pieces = match catalog {
            Some(c) => c.segments(&e.text, &e.emotes),
            None => crate::segments(&e.text, &e.emotes),
        };
        Self::with_segments(e, pieces)
    }

    fn with_segments(e: ChatEvent, pieces: Vec<Segment>) -> Self {
        let segments = pieces
            .into_iter()
            .map(|s| match s {
                Segment::Text(t) => ObsSegment {
                    kind: OBS_CHAT_SEGMENT_TEXT,
                    value: c(&t),
                    name: c(""),
                    flags: 0,
                },
                Segment::Emote { id, name } => ObsSegment {
                    kind: OBS_CHAT_SEGMENT_EMOTE,
                    value: c(&id),
                    name: c(&name),
                    flags: 0,
                },
                Segment::ThirdParty(e) => ObsSegment {
                    kind: OBS_CHAT_SEGMENT_THIRD_PARTY,
                    value: c(&e.url),
                    name: c(&e.name),
                    flags: if e.animated {
                        OBS_CHAT_SEGMENT_ANIMATED
                    } else {
                        0
                    } | if e.zero_width {
                        OBS_CHAT_SEGMENT_ZERO_WIDTH
                    } else {
                        0
                    },
                },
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
                c(&e.badge_versions.join(",")),
                c(&e.room_id),
                c(&e.user_id),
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
        Some(line) => Box::into_raw(Box::new(ObsChatEvent::new(crate::parse_twitch(line), None))),
        None => std::ptr::null_mut(),
    }
}

/// Like `obs_chat_parse_twitch`, and the message text also splits on the
/// catalog's 7TV, BetterTTV and FrankerFaceZ emotes.
///
/// # Safety
/// `line` is null or a NUL-terminated string; `catalog` is null or from
/// `obs_chat_catalog_new`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_parse_twitch_with(
    line: *const c_char,
    catalog: *const Catalog,
) -> *mut ObsChatEvent {
    // SAFETY: the caller's contract.
    let catalog = unsafe { catalog.as_ref() };
    // SAFETY: the caller's contract.
    match unsafe { text(line) } {
        Some(line) => Box::into_raw(Box::new(ObsChatEvent::new(
            crate::parse_twitch(line),
            catalog,
        ))),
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
    let Some(seg) = (unsafe { event.as_ref() }).and_then(|e| e.segments.get(index)) else {
        return std::ptr::null();
    };
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { kind.as_mut() } {
        *out = seg.kind;
    }
    seg.value.as_ptr()
}

/// Piece `index`'s emote name ("" for text), valid until the event is
/// freed; NULL past the end.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch*`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_segment_name(
    event: *const ObsChatEvent,
    index: usize,
) -> *const c_char {
    // SAFETY: the caller's contract.
    (unsafe { event.as_ref() })
        .and_then(|e| e.segments.get(index))
        .map_or(std::ptr::null(), |seg| seg.name.as_ptr())
}

/// Piece `index`'s OBS_CHAT_SEGMENT_ANIMATED / _ZERO_WIDTH bits; 0 past the
/// end.
///
/// # Safety
/// `event` is null or from `obs_chat_parse_twitch*`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_event_segment_flags(
    event: *const ObsChatEvent,
    index: usize,
) -> u32 {
    // SAFETY: the caller's contract.
    (unsafe { event.as_ref() })
        .and_then(|e| e.segments.get(index))
        .map_or(0, |seg| seg.flags)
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

fn provider(code: c_int) -> Option<Provider> {
    match code {
        OBS_CHAT_PROVIDER_7TV => Some(Provider::SevenTv),
        OBS_CHAT_PROVIDER_BTTV => Some(Provider::Bttv),
        OBS_CHAT_PROVIDER_FFZ => Some(Provider::Ffz),
        _ => None,
    }
}

fn scope(code: c_int) -> Option<Scope> {
    match code {
        OBS_CHAT_SCOPE_GLOBAL => Some(Scope::Global),
        OBS_CHAT_SCOPE_CHANNEL => Some(Scope::Channel),
        _ => None,
    }
}

/// An empty emote and badge catalog. Free with `obs_chat_catalog_free`.
#[unsafe(no_mangle)]
pub extern "C" fn obs_chat_catalog_new() -> *mut Catalog {
    Box::into_raw(Box::default())
}

/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_free(catalog: *mut Catalog) {
    if !catalog.is_null() {
        // SAFETY: the caller's contract: it came from Box::into_raw.
        drop(unsafe { Box::from_raw(catalog) });
    }
}

/// Replaces one provider's global or channel emotes with those in `json`
/// (that provider's API response). Returns how many emotes it read; 0 for
/// JSON it does not understand, which also clears that provider's emotes.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `json` is null or a
/// NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_load(
    catalog: *mut Catalog,
    provider_code: c_int,
    scope_code: c_int,
    json: *const c_char,
) -> usize {
    // SAFETY: the caller's contract.
    let (Some(cat), Some(p), Some(sc)) = (
        unsafe { catalog.as_mut() },
        provider(provider_code),
        scope(scope_code),
    ) else {
        return 0;
    };
    // SAFETY: the caller's contract.
    let json = unsafe { text(json) }.unwrap_or("");
    let found = match p {
        Provider::SevenTv => emotes::parse_seventv(json),
        Provider::Bttv => emotes::parse_bttv(json),
        Provider::Ffz => emotes::parse_ffz(json),
        /* provider() never maps to it: Twitch emotes load apart. */
        Provider::Twitch | Provider::Kick => Vec::new(),
    };
    cat.clear_emotes(p, sc);
    cat.add_emotes(sc, found)
}

/// Lists Helix's Twitch emotes in `json` in the picker, replacing the old
/// list or, with `append`, adding a later page. `*cursor` gets the next
/// page's cursor (free with `obs_chat_string_free`) or NULL. Returns how
/// many emotes it read.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `json` is null or a
/// NUL-terminated string; `cursor` is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_load_twitch_emotes(
    catalog: *mut Catalog,
    json: *const c_char,
    append: bool,
    cursor: *mut *mut c_char,
) -> usize {
    // SAFETY: the caller's contract.
    let (found, next) = emotes::parse_twitch_emotes(unsafe { text(json) }.unwrap_or(""));
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { cursor.as_mut() } {
        *out = next.map_or(std::ptr::null_mut(), owned);
    }
    let count = found.len();
    // SAFETY: the caller's contract.
    if let Some(cat) = unsafe { catalog.as_mut() } {
        cat.set_twitch_emotes(found, append);
    }
    count
}

fn provider_code(p: Provider) -> c_int {
    match p {
        Provider::SevenTv => OBS_CHAT_PROVIDER_7TV,
        Provider::Bttv => OBS_CHAT_PROVIDER_BTTV,
        Provider::Ffz => OBS_CHAT_PROVIDER_FFZ,
        Provider::Twitch => OBS_CHAT_PROVIDER_TWITCH,
        Provider::Kick => OBS_CHAT_PROVIDER_KICK,
    }
}

/// The emote picker's list (see `Catalog::picker`), one emote per line:
/// `provider\tname\turl\n`. Free with `obs_chat_string_free`; NULL for a
/// NULL catalog.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `filter` is null or a
/// NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_picker(
    catalog: *const Catalog,
    filter: *const c_char,
    limit: usize,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let Some(cat) = (unsafe { catalog.as_ref() }) else {
        return std::ptr::null_mut();
    };
    // SAFETY: the caller's contract.
    let filter = unsafe { text(filter) }.unwrap_or("");
    let mut out = String::new();
    for e in cat.picker(filter, limit) {
        out.push_str(&format!(
            "{}\t{}\t{}\n",
            provider_code(e.provider),
            e.name,
            e.url
        ));
    }
    owned(out)
}

/// Replaces the global or channel Twitch badge art with Helix's chat badges
/// response in `json`. Returns how many badge versions it read.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `json` is null or a
/// NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_load_badges(
    catalog: *mut Catalog,
    scope_code: c_int,
    json: *const c_char,
) -> usize {
    // SAFETY: the caller's contract.
    let (Some(cat), Some(sc)) = (unsafe { catalog.as_mut() }, scope(scope_code)) else {
        return 0;
    };
    // SAFETY: the caller's contract.
    let badges = emotes::parse_twitch_badges(unsafe { text(json) }.unwrap_or(""));
    let count = badges.len();
    cat.set_badges(sc, badges);
    count
}

/// A `set/version` badge's image URL, and its hover title in `*title` when
/// `title` is not null; NULL when the catalog has no art for it. Free both
/// with `obs_chat_string_free`.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `key` is null or a
/// NUL-terminated string; `title` is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_badge(
    catalog: *const Catalog,
    key: *const c_char,
    title: *mut *mut c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let art = (unsafe { catalog.as_ref() })
        .zip(unsafe { text(key) })
        .and_then(|(cat, key)| cat.badge(key));
    let Some(art) = art else {
        return std::ptr::null_mut();
    };
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { title.as_mut() } {
        *out = owned(art.title.clone());
    }
    owned(art.url.clone())
}

pub const OBS_CHAT_TOKEN_GRANTED: c_int = 0;
pub const OBS_CHAT_TOKEN_PENDING: c_int = 1;
pub const OBS_CHAT_TOKEN_SLOW_DOWN: c_int = 2;
pub const OBS_CHAT_TOKEN_RESTART: c_int = 3;
pub const OBS_CHAT_TOKEN_FAILED: c_int = 4;

/// Writes an owned copy of `s` to `out` when `out` is not null.
///
/// # Safety
/// `out` is null or writable.
unsafe fn put(out: *mut *mut c_char, s: &str) {
    // SAFETY: the caller's contract.
    if let Some(slot) = unsafe { out.as_mut() } {
        *slot = owned(s.to_owned());
    }
}

/// Reads Twitch's device authorization answer. On true, the strings are
/// written (free each with `obs_chat_string_free`) and the numbers set.
///
/// # Safety
/// `json` is null or a NUL-terminated string; every out pointer is null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_auth_device(
    json: *const c_char,
    device_code: *mut *mut c_char,
    user_code: *mut *mut c_char,
    verification_uri: *mut *mut c_char,
    interval: *mut u64,
    expires_in: *mut u64,
) -> bool {
    // SAFETY: the caller's contract.
    let Some(d) = (unsafe { text(json) }).and_then(crate::twitch_auth::parse_device_code) else {
        return false;
    };
    // SAFETY: the caller's contract, for each out pointer.
    unsafe {
        put(device_code, &d.device_code);
        put(user_code, &d.user_code);
        put(verification_uri, &d.verification_uri);
        if let Some(i) = interval.as_mut() {
            *i = d.interval;
        }
        if let Some(e) = expires_in.as_mut() {
            *e = d.expires_in;
        }
    }
    true
}

/// Reads a token answer (HTTP `status` and body) as OBS_CHAT_TOKEN_*. For
/// GRANTED the tokens are written (free with `obs_chat_string_free`); for
/// FAILED `*access_token` gets the reason.
///
/// # Safety
/// `json` is null or a NUL-terminated string; every out pointer is null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_auth_token(
    status: u16,
    json: *const c_char,
    access_token: *mut *mut c_char,
    refresh_token: *mut *mut c_char,
    expires_in: *mut u64,
) -> c_int {
    use crate::twitch_auth::TokenOutcome;
    // SAFETY: the caller's contract.
    let outcome = crate::twitch_auth::parse_token(status, unsafe { text(json) }.unwrap_or(""));
    match outcome {
        TokenOutcome::Granted {
            access_token: a,
            refresh_token: r,
            expires_in: e,
        } => {
            // SAFETY: the caller's contract, for each out pointer.
            unsafe {
                put(access_token, &a);
                put(refresh_token, &r);
                if let Some(slot) = expires_in.as_mut() {
                    *slot = e;
                }
            }
            OBS_CHAT_TOKEN_GRANTED
        }
        TokenOutcome::Pending => OBS_CHAT_TOKEN_PENDING,
        TokenOutcome::SlowDown => OBS_CHAT_TOKEN_SLOW_DOWN,
        TokenOutcome::Restart => OBS_CHAT_TOKEN_RESTART,
        TokenOutcome::Failed(reason) => {
            // SAFETY: the caller's contract.
            unsafe { put(access_token, &reason) };
            OBS_CHAT_TOKEN_FAILED
        }
    }
}

/// Reads `id.twitch.tv/oauth2/validate`: the signed-in user's id and login.
///
/// # Safety
/// `json` is null or a NUL-terminated string; the out pointers are null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_auth_validate(
    json: *const c_char,
    user_id: *mut *mut c_char,
    login: *mut *mut c_char,
) -> bool {
    // SAFETY: the caller's contract.
    let Some((id, name)) = (unsafe { text(json) }).and_then(crate::twitch_auth::parse_validate)
    else {
        return false;
    };
    // SAFETY: the caller's contract.
    unsafe {
        put(user_id, &id);
        put(login, &name);
    }
    true
}

/// Whether `id` is a Client ID this build can sign in with.
///
/// # Safety
/// `id` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_auth_valid_client_id(id: *const c_char) -> bool {
    // SAFETY: the caller's contract.
    unsafe { text(id) }.is_some_and(crate::twitch_auth::valid_client_id)
}

/// A 7TV paint, borrowed from the catalog until its next change.
pub type ObsChatPaint = crate::seventv::Paint;

pub const OBS_CHAT_PAINT_LINEAR: c_int = 0;
pub const OBS_CHAT_PAINT_RADIAL: c_int = 1;
pub const OBS_CHAT_PAINT_IMAGE: c_int = 2;

/// The SSE URL for one channel's 7TV cosmetics; NULL for a bad room id.
/// Free with `obs_chat_string_free`.
///
/// # Safety
/// `room_id` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_7tv_subscribe_url(room_id: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { text(room_id) }
        .and_then(crate::seventv::subscribe_url)
        .map_or(std::ptr::null_mut(), owned)
}

/// Applies one 7TV EventAPI `data:` payload. True when what some chatter
/// shows changed (redraw).
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `json` is null or a
/// NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_apply_7tv(
    catalog: *mut Catalog,
    json: *const c_char,
) -> bool {
    // SAFETY: the caller's contract.
    let (Some(cat), Some(json)) = (unsafe { catalog.as_mut() }, unsafe { text(json) }) else {
        return false;
    };
    crate::seventv::parse_dispatch(json).is_some_and(|d| cat.cosmetics.apply(d))
}

/// Forgets which chatters wear 7TV cosmetics (on a channel switch).
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_clear_7tv_users(catalog: *mut Catalog) {
    // SAFETY: the caller's contract.
    if let Some(cat) = unsafe { catalog.as_mut() } {
        cat.cosmetics.clear_users();
    }
}

/// The 7TV badge a chatter wears: its image URL, and tooltip in `*tooltip`;
/// NULL for none. Free both with `obs_chat_string_free`.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `twitch_id` is null or
/// a NUL-terminated string; `tooltip` is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_7tv_badge(
    catalog: *const Catalog,
    twitch_id: *const c_char,
    tooltip: *mut *mut c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let badge = (unsafe { catalog.as_ref() })
        .zip(unsafe { text(twitch_id) })
        .and_then(|(cat, id)| cat.cosmetics.badge_for(id));
    let Some(badge) = badge else {
        return std::ptr::null_mut();
    };
    // SAFETY: the caller's contract.
    unsafe { put(tooltip, &badge.tooltip) };
    owned(badge.url.clone())
}

/// The 7TV paint a chatter's name wears; NULL for none. Valid until the
/// catalog next changes.
///
/// # Safety
/// `catalog` is null or from `obs_chat_catalog_new`; `twitch_id` is null or
/// a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_catalog_7tv_paint(
    catalog: *const Catalog,
    twitch_id: *const c_char,
) -> *const ObsChatPaint {
    // SAFETY: the caller's contract.
    (unsafe { catalog.as_ref() })
        .zip(unsafe { text(twitch_id) })
        .and_then(|(cat, id)| cat.cosmetics.paint_for(id))
        .map_or(std::ptr::null(), std::ptr::from_ref)
}

/// OBS_CHAT_PAINT_*; the angle in degrees and whether it repeats.
///
/// # Safety
/// `paint` is from `obs_chat_catalog_7tv_paint`, still valid; the out
/// pointers are null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_paint_shape(
    paint: *const ObsChatPaint,
    angle: *mut f32,
    repeat: *mut bool,
) -> c_int {
    // SAFETY: the caller's contract.
    let Some(p) = (unsafe { paint.as_ref() }) else {
        return OBS_CHAT_PAINT_LINEAR;
    };
    // SAFETY: the caller's contract.
    unsafe {
        if let Some(a) = angle.as_mut() {
            *a = p.angle;
        }
        if let Some(r) = repeat.as_mut() {
            *r = p.repeat;
        }
    }
    match p.kind {
        crate::seventv::PaintKind::Linear => OBS_CHAT_PAINT_LINEAR,
        crate::seventv::PaintKind::Radial => OBS_CHAT_PAINT_RADIAL,
        crate::seventv::PaintKind::Image => OBS_CHAT_PAINT_IMAGE,
    }
}

/// How many gradient stops; stop `index` as (position 0..1, 0xRRGGBBAA).
/// A paint with no stops but a solid color reports it as one stop.
///
/// # Safety
/// `paint` is from `obs_chat_catalog_7tv_paint`, still valid; the out
/// pointers are null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_paint_stop(
    paint: *const ObsChatPaint,
    index: usize,
    at: *mut f32,
    rgba: *mut u32,
) -> usize {
    // SAFETY: the caller's contract.
    let Some(p) = (unsafe { paint.as_ref() }) else {
        return 0;
    };
    let stops: Vec<(f32, u32)> = if p.stops.is_empty() {
        p.color.map(|c| (0.0, c)).into_iter().collect()
    } else {
        p.stops.clone()
    };
    if let Some(&(pos, color)) = stops.get(index) {
        // SAFETY: the caller's contract.
        unsafe {
            if let Some(a) = at.as_mut() {
                *a = pos;
            }
            if let Some(c) = rgba.as_mut() {
                *c = color;
            }
        }
    }
    stops.len()
}

/// How many drop shadows; shadow `index` as offset, blur radius and color.
///
/// # Safety
/// `paint` is from `obs_chat_catalog_7tv_paint`, still valid; the out
/// pointers are null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_paint_shadow(
    paint: *const ObsChatPaint,
    index: usize,
    x: *mut f32,
    y: *mut f32,
    radius: *mut f32,
    rgba: *mut u32,
) -> usize {
    // SAFETY: the caller's contract.
    let Some(p) = (unsafe { paint.as_ref() }) else {
        return 0;
    };
    if let Some(s) = p.shadows.get(index) {
        // SAFETY: the caller's contract.
        unsafe {
            for (out, v) in [(x, s.x), (y, s.y), (radius, s.radius)] {
                if let Some(o) = out.as_mut() {
                    *o = v;
                }
            }
            if let Some(c) = rgba.as_mut() {
                *c = s.rgba;
            }
        }
    }
    p.shadows.len()
}

/// The paint's id, so a drawn name can be cached per paint. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// `paint` is from `obs_chat_catalog_7tv_paint`, still valid.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_paint_id(paint: *const ObsChatPaint) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { paint.as_ref() }.map_or(std::ptr::null_mut(), |p| owned(p.id.clone()))
}

/// Whether the token a `validate` answer describes carries `scope`.
///
/// # Safety
/// `json` and `scope` are null or NUL-terminated strings.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_auth_has_scope(
    json: *const c_char,
    scope: *const c_char,
) -> bool {
    // SAFETY: the caller's contract.
    match unsafe { (text(json), text(scope)) } {
        (Some(json), Some(scope)) => crate::twitch_auth::validate_has_scope(json, scope),
        _ => false,
    }
}

/// The JSON body for `POST /helix/chat/messages`; NULL when there is
/// nothing to send, it is too long, or an id is bad. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_send_body(
    broadcaster_id: *const c_char,
    sender_id: *const c_char,
    message: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let (Some(room), Some(me), Some(message)) =
        (unsafe { (text(broadcaster_id), text(sender_id), text(message)) })
    else {
        return std::ptr::null_mut();
    };
    crate::twitch_auth::send_body(room, me, message).map_or(std::ptr::null_mut(), owned)
}

pub const OBS_CHAT_SEND_SENT: c_int = 0;
pub const OBS_CHAT_SEND_DROPPED: c_int = 1;
pub const OBS_CHAT_SEND_UNAUTHORIZED: c_int = 2;
pub const OBS_CHAT_SEND_MISSING_SCOPE: c_int = 3;
pub const OBS_CHAT_SEND_FAILED: c_int = 4;

/// Reads a send answer (HTTP `status` and body) as OBS_CHAT_SEND_*. For
/// DROPPED and FAILED, `*reason` gets Twitch's message when it gave one
/// (free with `obs_chat_string_free`); otherwise it is left alone.
///
/// # Safety
/// `json` is null or a NUL-terminated string; `reason` is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_send_result(
    status: u16,
    json: *const c_char,
    reason: *mut *mut c_char,
) -> c_int {
    use crate::twitch_auth::SendOutcome;
    // SAFETY: the caller's contract.
    let outcome = crate::twitch_auth::parse_send(status, unsafe { text(json) }.unwrap_or(""));
    let (code, why) = match outcome {
        SendOutcome::Sent => (OBS_CHAT_SEND_SENT, String::new()),
        SendOutcome::Dropped(why) => (OBS_CHAT_SEND_DROPPED, why),
        SendOutcome::Unauthorized => (OBS_CHAT_SEND_UNAUTHORIZED, String::new()),
        SendOutcome::MissingScope => (OBS_CHAT_SEND_MISSING_SCOPE, String::new()),
        SendOutcome::Failed(why) => (OBS_CHAT_SEND_FAILED, why),
    };
    if !why.is_empty() {
        // SAFETY: the caller's contract.
        unsafe { put(reason, &why) };
    }
    code
}

/// Writes a `GET /channels` answer's title, category name and category id
/// (each freed with `obs_chat_string_free`); false without a channel.
///
/// # Safety
/// `json` is null or a NUL-terminated string; each output is null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_channel_info(
    json: *const c_char,
    title: *mut *mut c_char,
    category: *mut *mut c_char,
    category_id: *mut *mut c_char,
) -> bool {
    // SAFETY: the caller's contract.
    let Some(info) = crate::stream_info::parse_channel(unsafe { text(json) }.unwrap_or("")) else {
        return false;
    };
    for (out, value) in [
        (title, info.title),
        (category, info.category),
        (category_id, info.category_id),
    ] {
        // SAFETY: the caller's contract.
        if let Some(out) = unsafe { out.as_mut() } {
            *out = owned(value);
        }
    }
    true
}

/// Writes a `GET /streams` answer's viewers and start (seconds since
/// 1970); false when the channel is offline.
///
/// # Safety
/// `json` is null or a NUL-terminated string; each output is null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_stream_live(
    json: *const c_char,
    viewers: *mut u64,
    started_unix: *mut i64,
) -> bool {
    // SAFETY: the caller's contract.
    let Some(live) = crate::stream_info::parse_stream(unsafe { text(json) }.unwrap_or("")) else {
        return false;
    };
    // SAFETY: the caller's contract.
    unsafe {
        if let Some(out) = viewers.as_mut() {
            *out = live.viewers;
        }
        if let Some(out) = started_unix.as_mut() {
            *out = live.started_unix;
        }
    }
    true
}

/// A `GET /search/categories` answer as `id\tname\tbox art URL\n` lines. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// `json` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_categories(json: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    let found = crate::stream_info::parse_categories(unsafe { text(json) }.unwrap_or(""));
    let mut out = String::new();
    for (id, name, art) in found {
        out.push_str(&format!(
            "{id}\t{}\t{art}\n",
            name.replace(['\t', '\n'], " ")
        ));
    }
    owned(out)
}

/// The `PATCH /channels` body for `title` and `category_id` (empty keeps
/// the category); NULL for an empty or too long title. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// Both are null or NUL-terminated strings.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_channel_update_body(
    title: *const c_char,
    category_id: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let (title, id) = unsafe { (text(title).unwrap_or(""), text(category_id).unwrap_or("")) };
    crate::stream_info::channel_update_body(title, id).map_or(std::ptr::null_mut(), owned)
}

/// New follows in a `GET /channels/followers` answer since `*newest`
/// (seconds since 1970; -1 before the first list, which brings the newest
/// few as history), one `followed_at\tname` line each, oldest first.
/// Updates `*newest`. Free with `obs_chat_string_free`.
///
/// # Safety
/// `json` is null or a NUL-terminated string; `newest` is writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_new_follows(
    json: *const c_char,
    newest: *mut i64,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let Some(slot) = (unsafe { newest.as_mut() }) else {
        return owned(String::new());
    };
    let mut known = (*slot >= 0).then_some(*slot);
    // SAFETY: the caller's contract.
    let follows = crate::stream_info::new_follows(unsafe { text(json) }.unwrap_or(""), &mut known);
    *slot = known.unwrap_or(-1);
    let mut out = String::new();
    for (name, at) in follows {
        out.push_str(&format!("{at}\t{}\n", name.replace(['\t', '\n'], " ")));
    }
    owned(out)
}

// ---- WebSocket (EventSub, Kick chat) ----

/// `obs_chat_ws_reader_next`: no whole frame yet.
pub const OBS_CHAT_WS_NONE: c_int = -1;
/// `obs_chat_ws_reader_next`: the peer broke the protocol; close.
pub const OBS_CHAT_WS_ERROR: c_int = -2;

fn bytes_out(bytes: Vec<u8>, len: *mut usize) -> *mut u8 {
    let boxed = bytes.into_boxed_slice();
    // SAFETY: the caller's contract: `len` is null or writable.
    if let Some(slot) = unsafe { len.as_mut() } {
        *slot = boxed.len();
    }
    Box::into_raw(boxed).cast::<u8>()
}

/// # Safety
/// `data` is null or `len` readable bytes.
unsafe fn bytes_in<'a>(data: *const u8, len: usize) -> &'a [u8] {
    if data.is_null() || len == 0 {
        return &[];
    }
    // SAFETY: the caller's contract.
    unsafe { std::slice::from_raw_parts(data, len) }
}

/// A masked client frame (`mask` big-endian) of `len` bytes from `data`;
/// its size in `*out_len`. Free with `obs_chat_ws_bytes_free`.
///
/// # Safety
/// `data` is null or `len` readable bytes; `out_len` is writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_frame(
    opcode: c_int,
    data: *const u8,
    len: usize,
    mask: u32,
    out_len: *mut usize,
) -> *mut u8 {
    // SAFETY: the caller's contract.
    let payload = unsafe { bytes_in(data, len) };
    let frame = crate::websocket::client_frame((opcode & 0x0F) as u8, payload, mask.to_be_bytes());
    bytes_out(frame, out_len)
}

/// # Safety
/// `bytes` is null or from this crate with its `len`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_bytes_free(bytes: *mut u8, len: usize) {
    if !bytes.is_null() {
        // SAFETY: the caller's contract: it came from Box<[u8]>::into_raw.
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(bytes, len)) });
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn obs_chat_ws_reader_new() -> *mut crate::websocket::Reader {
    Box::into_raw(Box::default())
}

/// # Safety
/// `reader` is null or from `obs_chat_ws_reader_new`, not yet freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_reader_free(reader: *mut crate::websocket::Reader) {
    if !reader.is_null() {
        // SAFETY: the caller's contract.
        drop(unsafe { Box::from_raw(reader) });
    }
}

/// Bytes read from the socket.
///
/// # Safety
/// `reader` is live; `data` is null or `len` readable bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_reader_push(
    reader: *mut crate::websocket::Reader,
    data: *const u8,
    len: usize,
) {
    // SAFETY: the caller's contract.
    if let Some(r) = unsafe { reader.as_mut() } {
        // SAFETY: the caller's contract.
        r.push(unsafe { bytes_in(data, len) });
    }
}

/// The next message's opcode with its payload in `*payload`/`*len` (free
/// with `obs_chat_ws_bytes_free`), `OBS_CHAT_WS_NONE` or `OBS_CHAT_WS_ERROR`.
///
/// # Safety
/// `reader` is live; `payload` and `len` are writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_reader_next(
    reader: *mut crate::websocket::Reader,
    payload: *mut *mut u8,
    len: *mut usize,
) -> c_int {
    // SAFETY: the caller's contract.
    let (Some(r), Some(out)) = (unsafe { reader.as_mut() }, unsafe { payload.as_mut() }) else {
        return OBS_CHAT_WS_ERROR;
    };
    match r.next_frame() {
        Ok(Some(frame)) => {
            *out = bytes_out(frame.payload, len);
            c_int::from(frame.opcode)
        }
        Ok(None) => OBS_CHAT_WS_NONE,
        Err(_) => OBS_CHAT_WS_ERROR,
    }
}

/// The HTTP upgrade request; NULL for a NULL argument. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ws_handshake(
    host: *const c_char,
    path: *const c_char,
    key: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    match unsafe { (text(host), text(path), text(key)) } {
        (Some(h), Some(p), Some(k)) => owned(crate::websocket::handshake_request(h, p, k)),
        _ => std::ptr::null_mut(),
    }
}

// ---- Twitch EventSub ----

pub const OBS_CHAT_EVENTSUB_OTHER: c_int = 0;
pub const OBS_CHAT_EVENTSUB_WELCOME: c_int = 1;
pub const OBS_CHAT_EVENTSUB_KEEPALIVE: c_int = 2;
pub const OBS_CHAT_EVENTSUB_RECONNECT: c_int = 3;
pub const OBS_CHAT_EVENTSUB_REVOKED: c_int = 4;
pub const OBS_CHAT_EVENTSUB_FOLLOW: c_int = 5;
pub const OBS_CHAT_EVENTSUB_REDEMPTION: c_int = 6;
pub const OBS_CHAT_EVENTSUB_HYPE_TRAIN_BEGIN: c_int = 7;
pub const OBS_CHAT_EVENTSUB_HYPE_TRAIN_END: c_int = 8;
pub const OBS_CHAT_EVENTSUB_POLL_BEGIN: c_int = 9;
pub const OBS_CHAT_EVENTSUB_POLL_END: c_int = 10;
pub const OBS_CHAT_EVENTSUB_PREDICTION_BEGIN: c_int = 11;
pub const OBS_CHAT_EVENTSUB_PREDICTION_END: c_int = 12;

/// Reads one EventSub message: returns its `OBS_CHAT_EVENTSUB_*` kind, the
/// message id in `*id`, up to three texts in `*a`, `*b`, `*c` and a number
/// in `*number` (see obs-chat.h for which). Every non-null string out-pointer
/// gets a string (maybe empty); free each with `obs_chat_string_free`.
///
/// # Safety
/// `json` is null or a NUL-terminated string; each out-pointer is null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_eventsub_parse(
    json: *const c_char,
    id: *mut *mut c_char,
    a: *mut *mut c_char,
    b: *mut *mut c_char,
    c: *mut *mut c_char,
    number: *mut i64,
) -> c_int {
    use crate::eventsub::EventSub as E;
    // SAFETY: the caller's contract.
    let (message_id, event) = crate::eventsub::parse(unsafe { text(json) }.unwrap_or(""));
    let none = String::new;
    let (kind, texts, n): (c_int, [String; 3], i64) = match event {
        E::Welcome {
            session_id,
            keepalive_secs,
        } => (
            OBS_CHAT_EVENTSUB_WELCOME,
            [session_id, none(), none()],
            i64::try_from(keepalive_secs).unwrap_or(10),
        ),
        E::Keepalive => (OBS_CHAT_EVENTSUB_KEEPALIVE, [none(), none(), none()], 0),
        E::Reconnect { url } => (OBS_CHAT_EVENTSUB_RECONNECT, [url, none(), none()], 0),
        E::Revoked { kind } => (OBS_CHAT_EVENTSUB_REVOKED, [kind, none(), none()], 0),
        E::Follow { user } => (OBS_CHAT_EVENTSUB_FOLLOW, [user, none(), none()], 0),
        E::Redemption {
            user,
            reward,
            cost,
            input,
        } => (OBS_CHAT_EVENTSUB_REDEMPTION, [user, reward, input], cost),
        E::HypeTrainBegin { level } => (
            OBS_CHAT_EVENTSUB_HYPE_TRAIN_BEGIN,
            [none(), none(), none()],
            level,
        ),
        E::HypeTrainEnd { level } => (
            OBS_CHAT_EVENTSUB_HYPE_TRAIN_END,
            [none(), none(), none()],
            level,
        ),
        E::PollBegin { title } => (OBS_CHAT_EVENTSUB_POLL_BEGIN, [title, none(), none()], 0),
        E::PollEnd { title, winner } => (OBS_CHAT_EVENTSUB_POLL_END, [title, winner, none()], 0),
        E::PredictionBegin { title } => (
            OBS_CHAT_EVENTSUB_PREDICTION_BEGIN,
            [title, none(), none()],
            0,
        ),
        E::PredictionEnd { title, winner } => {
            (OBS_CHAT_EVENTSUB_PREDICTION_END, [title, winner, none()], 0)
        }
        E::Other => (OBS_CHAT_EVENTSUB_OTHER, [none(), none(), none()], 0),
    };
    let [ta, tb, tc] = texts;
    for (slot, value) in [(id, message_id), (a, ta), (b, tb), (c, tc)] {
        // SAFETY: the caller's contract.
        if let Some(out) = unsafe { slot.as_mut() } {
            *out = owned(value);
        }
    }
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { number.as_mut() } {
        *out = n;
    }
    kind
}

/// The subscriptions to ask Helix for, one `type\tbody` line each. Free
/// with `obs_chat_string_free`; NULL for a NULL argument.
///
/// # Safety
/// Each argument is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_eventsub_subscriptions(
    broadcaster_id: *const c_char,
    user_id: *const c_char,
    session_id: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let (Some(b), Some(u), Some(s)) =
        (unsafe { (text(broadcaster_id), text(user_id), text(session_id)) })
    else {
        return std::ptr::null_mut();
    };
    let mut out = String::new();
    for ((kind, _), body) in crate::eventsub::SUBSCRIPTIONS
        .iter()
        .zip(crate::eventsub::subscriptions(b, u, s))
    {
        out.push_str(kind);
        out.push('\t');
        out.push_str(&body);
        out.push('\n');
    }
    owned(out)
}

// ---- Kick chat ----

pub const OBS_CHAT_KICK_OTHER: c_int = 0;
pub const OBS_CHAT_KICK_CONNECTED: c_int = 1;
pub const OBS_CHAT_KICK_PING: c_int = 2;
pub const OBS_CHAT_KICK_PONG: c_int = 3;
pub const OBS_CHAT_KICK_SUBSCRIBED: c_int = 4;
pub const OBS_CHAT_KICK_ERROR: c_int = 5;
pub const OBS_CHAT_KICK_CHAT: c_int = 6;
/// `obs_chat_kick_normalize`: a channel name, or a chatroom id.
pub const OBS_CHAT_KICK_SLUG: c_int = 1;
pub const OBS_CHAT_KICK_CHATROOM: c_int = 2;

/// One message from Kick's Pusher socket as an `OBS_CHAT_KICK_*` kind.
/// CONNECTED sets `*timeout` (seconds of quiet before a ping); CHAT, and
/// ERROR (a NOTICE with the reason as text), set `*event`, freed with
/// `obs_chat_event_free`; otherwise `*event` is NULL.
///
/// # Safety
/// `json` is null or a NUL-terminated string; the out-pointers are null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_kick_parse(
    json: *const c_char,
    timeout: *mut u64,
    event: *mut *mut ObsChatEvent,
) -> c_int {
    use crate::kick::KickFrame as F;
    // SAFETY: the caller's contract.
    let frame = crate::kick::parse_kick(unsafe { text(json) }.unwrap_or(""));
    let (kind, made) = match frame {
        F::Connected { activity_timeout } => {
            // SAFETY: the caller's contract.
            if let Some(t) = unsafe { timeout.as_mut() } {
                *t = activity_timeout;
            }
            (OBS_CHAT_KICK_CONNECTED, None)
        }
        F::Ping => (OBS_CHAT_KICK_PING, None),
        F::Pong => (OBS_CHAT_KICK_PONG, None),
        F::Subscribed => (OBS_CHAT_KICK_SUBSCRIBED, None),
        F::Error(why) => {
            let notice = ChatEvent {
                kind: EventKind::Notice,
                text: why,
                ..ChatEvent::default()
            };
            (
                OBS_CHAT_KICK_ERROR,
                Some(ObsChatEvent::with_segments(notice, Vec::new())),
            )
        }
        F::Chat(e, pieces) => (
            OBS_CHAT_KICK_CHAT,
            Some(ObsChatEvent::with_segments(*e, pieces)),
        ),
        F::Other => (OBS_CHAT_KICK_OTHER, None),
    };
    // SAFETY: the caller's contract.
    if let Some(out) = unsafe { event.as_mut() } {
        *out = made.map_or(std::ptr::null_mut(), |e| Box::into_raw(Box::new(e)));
    }
    kind
}

/// Kick's Pusher URL (static; do not free).
#[unsafe(no_mangle)]
pub extern "C" fn obs_chat_kick_url() -> *const c_char {
    static URL: std::sync::LazyLock<CString> =
        std::sync::LazyLock::new(|| c(crate::kick::PUSHER_URL));
    URL.as_ptr()
}

/// A Pusher ping to send after a quiet spell (static; do not free).
#[unsafe(no_mangle)]
pub extern "C" fn obs_chat_kick_ping() -> *const c_char {
    static PING: std::sync::LazyLock<CString> = std::sync::LazyLock::new(|| c(crate::kick::PING));
    PING.as_ptr()
}

/// The answer to Pusher's ping (static; do not free).
#[unsafe(no_mangle)]
pub extern "C" fn obs_chat_kick_pong() -> *const c_char {
    static PONG: std::sync::LazyLock<CString> = std::sync::LazyLock::new(|| c(crate::kick::PONG));
    PONG.as_ptr()
}

/// The subscribe message for a chatroom; NULL for NULL. Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// `chatroom_id` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_kick_subscribe(chatroom_id: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { text(chatroom_id) }
        .map_or(std::ptr::null_mut(), |id| owned(crate::kick::subscribe(id)))
}

/// The chatroom id in a kick.com channel answer; NULL without one. Free
/// with `obs_chat_string_free`.
///
/// # Safety
/// `json` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_kick_chatroom_id(json: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    unsafe { text(json) }
        .and_then(crate::kick::chatroom_id)
        .map_or(std::ptr::null_mut(), owned)
}

/// What the user typed: `OBS_CHAT_KICK_SLUG` or `OBS_CHAT_KICK_CHATROOM`
/// with the value in `*value` (free with `obs_chat_string_free`), or 0 with
/// `*value` NULL.
///
/// # Safety
/// `typed` is null or a NUL-terminated string; `value` is null or writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_kick_normalize(
    typed: *const c_char,
    value: *mut *mut c_char,
) -> c_int {
    use crate::kick::KickTarget;
    // SAFETY: the caller's contract.
    let target = unsafe { text(typed) }.and_then(crate::kick::normalize_kick);
    let (kind, v) = match target {
        Some(KickTarget::Slug(s)) => (OBS_CHAT_KICK_SLUG, owned(s)),
        Some(KickTarget::Chatroom(id)) => (OBS_CHAT_KICK_CHATROOM, owned(id)),
        None => (0, std::ptr::null_mut()),
    };
    // SAFETY: the caller's contract.
    match unsafe { value.as_mut() } {
        Some(out) => *out = v,
        // SAFETY: `v` came from `owned` above.
        None => unsafe { obs_chat_string_free(v) },
    }
    kind
}

// ---- Typed commands and moderation ----

pub const OBS_CHAT_COMMAND_NONE: c_int = 0;
pub const OBS_CHAT_COMMAND_RAID: c_int = 1;
pub const OBS_CHAT_COMMAND_CANCEL_RAID: c_int = 2;
pub const OBS_CHAT_COMMAND_BAN: c_int = 3;
pub const OBS_CHAT_COMMAND_UNBAN: c_int = 4;
pub const OBS_CHAT_COMMAND_CLEAR: c_int = 5;
pub const OBS_CHAT_COMMAND_USAGE: c_int = 6;
pub const OBS_CHAT_COMMAND_UNSUPPORTED: c_int = 7;

/// What the user typed, as an `OBS_CHAT_COMMAND_*`. `*name` gets the
/// person's login (RAID, BAN, UNBAN) or the command (USAGE, UNSUPPORTED),
/// `*reason` and `*seconds` (0: for good) a ban's. Free both strings with
/// `obs_chat_string_free`.
///
/// # Safety
/// `typed` is null or a NUL-terminated string; the out-pointers are null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_command(
    typed: *const c_char,
    name: *mut *mut c_char,
    reason: *mut *mut c_char,
    seconds: *mut u32,
) -> c_int {
    use crate::moderation::Command as C;
    // SAFETY: the caller's contract.
    let command = crate::moderation::command(unsafe { text(typed) }.unwrap_or(""));
    let none = String::new;
    let (kind, who, why, time) = match command {
        C::None => (OBS_CHAT_COMMAND_NONE, none(), none(), 0),
        C::Raid(login) => (OBS_CHAT_COMMAND_RAID, login, none(), 0),
        C::CancelRaid => (OBS_CHAT_COMMAND_CANCEL_RAID, none(), none(), 0),
        C::Ban {
            login,
            seconds,
            reason,
        } => (OBS_CHAT_COMMAND_BAN, login, reason, seconds),
        C::Unban(login) => (OBS_CHAT_COMMAND_UNBAN, login, none(), 0),
        C::Clear => (OBS_CHAT_COMMAND_CLEAR, none(), none(), 0),
        C::Usage(name) => (OBS_CHAT_COMMAND_USAGE, name, none(), 0),
        C::Unsupported(name) => (OBS_CHAT_COMMAND_UNSUPPORTED, name, none(), 0),
    };
    // SAFETY: the caller's contract.
    unsafe {
        put(name, &who);
        put(reason, &why);
        if let Some(out) = seconds.as_mut() {
            *out = time;
        }
    }
    kind
}

/// The `POST /moderation/bans` body (`seconds` 0: for good); NULL for a bad
/// user id. Free with `obs_chat_string_free`.
///
/// # Safety
/// Both strings are null or NUL-terminated.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_ban_body(
    user_id: *const c_char,
    seconds: u32,
    reason: *const c_char,
) -> *mut c_char {
    // SAFETY: the caller's contract.
    let (id, why) = unsafe { (text(user_id).unwrap_or(""), text(reason).unwrap_or("")) };
    crate::moderation::ban_body(id, seconds, why).map_or(std::ptr::null_mut(), owned)
}

/// Reads a `GET /users?login=` answer: the user's id and display name (free
/// both with `obs_chat_string_free`); false, setting nothing, without one.
///
/// # Safety
/// `json` is null or a NUL-terminated string; the out-pointers are null or
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_user(
    json: *const c_char,
    id: *mut *mut c_char,
    display: *mut *mut c_char,
) -> bool {
    // SAFETY: the caller's contract.
    let Some((found, name)) = crate::moderation::parse_user(unsafe { text(json) }.unwrap_or(""))
    else {
        return false;
    };
    // SAFETY: the caller's contract.
    unsafe {
        put(id, &found);
        put(display, &name);
    }
    true
}

/// Why Helix refused, in Twitch's words (maybe empty). Free with
/// `obs_chat_string_free`.
///
/// # Safety
/// `json` is null or a NUL-terminated string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_chat_helix_error(json: *const c_char) -> *mut c_char {
    // SAFETY: the caller's contract.
    owned(crate::moderation::helix_error(
        unsafe { text(json) }.unwrap_or(""),
    ))
}

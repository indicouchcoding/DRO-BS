//! Twitch sign-in for the chat dock: OAuth device code grant for a public
//! client (no client secret ships in the app), then Helix requests with the
//! user token. The frontend does the HTTP; this module reads the answers.
//!
//! Flow: POST `id.twitch.tv/oauth2/device` -> show `user_code`, open
//! `verification_uri` -> poll `id.twitch.tv/oauth2/token` every `interval`
//! seconds -> access and refresh token. A public client's refresh token
//! lasts 30 days; after that the user connects again.

use serde_json::Value;

/// What the device authorization request returned.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DeviceCode {
    pub device_code: String,
    pub user_code: String,
    pub verification_uri: String,
    /// Seconds between token polls (at least 1).
    pub interval: u64,
    /// Seconds until the code expires.
    pub expires_in: u64,
}

/// What a token request (device code or refresh) answered.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum TokenOutcome {
    Granted {
        access_token: String,
        refresh_token: String,
        expires_in: u64,
    },
    /// The user has not approved yet: poll again after the interval.
    Pending,
    /// Polling too fast: add 5 seconds to the interval (RFC 8628 3.5).
    SlowDown,
    /// The code expired, the user said no, or the refresh token is no
    /// longer valid: start over.
    Restart,
    /// Anything else (network trouble, a Twitch outage): try again later.
    Failed(String),
}

fn parse(json: &str) -> Option<Value> {
    serde_json::from_str(json).ok()
}

fn text(v: &Value, key: &str) -> Option<String> {
    v.get(key)
        .and_then(Value::as_str)
        .filter(|s| !s.is_empty())
        .map(str::to_owned)
}

fn number(v: &Value, key: &str) -> Option<u64> {
    v.get(key).and_then(Value::as_u64)
}

pub fn parse_device_code(json: &str) -> Option<DeviceCode> {
    let v = parse(json)?;
    Some(DeviceCode {
        device_code: text(&v, "device_code")?,
        user_code: text(&v, "user_code")?,
        verification_uri: text(&v, "verification_uri").filter(|u| u.starts_with("https://"))?,
        interval: number(&v, "interval").unwrap_or(5).max(1),
        expires_in: number(&v, "expires_in").unwrap_or(1800),
    })
}

/// Reads a token answer. Twitch puts the error code in `message` (and the
/// standard `error` in some answers), so both are read.
pub fn parse_token(status: u16, json: &str) -> TokenOutcome {
    let v = parse(json);
    if status == 200 {
        let granted = v.as_ref().and_then(|v| {
            Some(TokenOutcome::Granted {
                access_token: text(v, "access_token")?,
                refresh_token: text(v, "refresh_token").unwrap_or_default(),
                expires_in: number(v, "expires_in").unwrap_or(0),
            })
        });
        return granted.unwrap_or_else(|| TokenOutcome::Failed("no access token".into()));
    }
    let code = v
        .as_ref()
        .and_then(|v| text(v, "message").or_else(|| text(v, "error")))
        .unwrap_or_default();
    match code.to_ascii_lowercase().as_str() {
        "authorization_pending" => TokenOutcome::Pending,
        "slow_down" => TokenOutcome::SlowDown,
        "expired_token" | "access_denied" | "invalid device code" | "invalid refresh token" => {
            TokenOutcome::Restart
        }
        _ if status == 400 || status == 401 => TokenOutcome::Restart,
        _ if code.is_empty() => TokenOutcome::Failed(format!("HTTP {status}")),
        _ => TokenOutcome::Failed(code),
    }
}

/// The signed-in user's id and login from `id.twitch.tv/oauth2/validate`.
pub fn parse_validate(json: &str) -> Option<(String, String)> {
    let v = parse(json)?;
    Some((text(&v, "user_id")?, text(&v, "login")?))
}

/// A Twitch Client ID as the build bakes it in: 1-64 of a-z and 0-9.
/// Anything else means no sign-in in this build.
pub fn valid_client_id(id: &str) -> bool {
    !id.is_empty()
        && id.len() <= 64
        && id
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit())
}

/// The scope that lets the signed-in user send chat messages (Helix
/// `POST /helix/chat/messages`).
pub const SEND_SCOPE: &str = "user:write:chat";

/// Twitch's limit for one chat message, in characters.
pub const MAX_MESSAGE_CHARS: usize = 500;

/// Whether the token `validate` describes carries `scope`. Tokens from
/// before the dock could send only have `chat:read`.
pub fn validate_has_scope(json: &str, scope: &str) -> bool {
    parse(json)
        .and_then(|v| v.get("scopes").and_then(Value::as_array).cloned())
        .is_some_and(|scopes| scopes.iter().any(|s| s.as_str() == Some(scope)))
}

fn twitch_id(id: &str) -> bool {
    !id.is_empty() && id.len() <= 20 && id.bytes().all(|b| b.is_ascii_digit())
}

/// The JSON body for `POST /helix/chat/messages`: `message` trimmed and
/// kept to one line. None when there is nothing to send, it is over
/// Twitch's limit, or an id isn't a Twitch user id.
pub fn send_body(broadcaster_id: &str, sender_id: &str, message: &str) -> Option<String> {
    if !twitch_id(broadcaster_id) || !twitch_id(sender_id) {
        return None;
    }
    let line = message
        .split(['\r', '\n'])
        .map(str::trim)
        .filter(|part| !part.is_empty())
        .collect::<Vec<_>>()
        .join(" ");
    let line = line.trim();
    if line.is_empty() || line.chars().count() > MAX_MESSAGE_CHARS {
        return None;
    }
    let body = serde_json::json!({
        "broadcaster_id": broadcaster_id,
        "sender_id": sender_id,
        "message": line,
    });
    Some(body.to_string())
}

/// What `POST /helix/chat/messages` answered.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SendOutcome {
    Sent,
    /// Twitch took the request but didn't post it (AutoMod, duplicate,
    /// slow mode, followers-only ...): its reason, for the user.
    Dropped(String),
    /// The token expired or was revoked: refresh it and try once more.
    Unauthorized,
    /// The token can't send (signed in before sending existed): connect
    /// Twitch again.
    MissingScope,
    /// Anything else, with Twitch's message when it gave one.
    Failed(String),
}

pub fn parse_send(status: u16, json: &str) -> SendOutcome {
    let v = parse(json);
    let message = v
        .as_ref()
        .and_then(|v| text(v, "message"))
        .unwrap_or_default();
    match status {
        200 => {
            let first = v
                .as_ref()
                .and_then(|v| v.get("data"))
                .and_then(Value::as_array)
                .and_then(|data| data.first());
            match first {
                Some(item) if item.get("is_sent").and_then(Value::as_bool) == Some(true) => {
                    SendOutcome::Sent
                }
                Some(item) => SendOutcome::Dropped(
                    item.get("drop_reason")
                        .and_then(|r| text(r, "message"))
                        .unwrap_or_default(),
                ),
                None => SendOutcome::Failed(message),
            }
        }
        401 if message.to_ascii_lowercase().contains("scope") => SendOutcome::MissingScope,
        401 => SendOutcome::Unauthorized,
        _ => SendOutcome::Failed(message),
    }
}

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

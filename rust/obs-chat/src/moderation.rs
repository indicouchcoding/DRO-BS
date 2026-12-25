//! Typed chat commands and the Helix calls behind them (DRO-BS). Twitch
//! doesn't run "/raid", "/ban" and the rest when an app sends them as chat,
//! so the Chat dock reads them itself and calls Helix instead.

use serde_json::{Map, Value, json};

/// Twitch's own default for "/timeout name".
const DEFAULT_TIMEOUT: u32 = 600;
/// Twitch's longest timeout: two weeks.
const MAX_TIMEOUT: u32 = 1_209_600;
/// Twitch's limit on a ban's reason, in characters.
const MAX_REASON_CHARS: usize = 500;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Command {
    /// Plain chat: send it.
    None,
    Raid(String),
    CancelRaid,
    /// `seconds` 0 is a permanent ban.
    Ban {
        login: String,
        seconds: u32,
        reason: String,
    },
    Unban(String),
    /// Clear the whole chat.
    Clear,
    /// A command DRO-BS runs, without a (valid) name or time.
    Usage(String),
    /// A command DRO-BS doesn't run.
    Unsupported(String),
}

fn login(word: Option<&str>) -> Option<String> {
    let word = word?;
    crate::normalize_channel(word.strip_prefix('@').unwrap_or(word))
}

/// "30", "30s", "5m", "2h", "1d" or "1w" in seconds.
fn seconds(word: &str) -> Option<u32> {
    let digits = word.trim_end_matches(|c: char| c.is_ascii_alphabetic());
    let unit = match &word[digits.len()..] {
        "" | "s" => 1,
        "m" => 60,
        "h" => 3600,
        "d" => 86_400,
        "w" => 604_800,
        _ => return None,
    };
    let n: u64 = digits.parse().ok()?;
    u32::try_from(n.saturating_mul(unit).min(u64::from(MAX_TIMEOUT))).ok()
}

/// What the user typed in the send box.
pub fn command(typed: &str) -> Command {
    let Some(rest) = typed.trim().strip_prefix('/') else {
        return Command::None;
    };
    let mut words = rest.split_whitespace();
    let name = words.next().unwrap_or("").to_ascii_lowercase();
    if rest.starts_with(char::is_whitespace)
        || !name.starts_with(|c: char| c.is_ascii_alphabetic())
        || name == "me"
    {
        return Command::None;
    }
    let usage = Command::Usage(name.clone());
    match name.as_str() {
        /* Extra words mean a typo: never raid whoever the first one names. */
        "raid" => match (login(words.next()), words.next()) {
            (Some(login), None) => Command::Raid(login),
            _ => usage,
        },
        "unraid" => Command::CancelRaid,
        "unban" | "untimeout" => login(words.next()).map_or(usage, Command::Unban),
        "clear" => Command::Clear,
        "ban" => login(words.next()).map_or(usage, |login| Command::Ban {
            login,
            seconds: 0,
            reason: words.collect::<Vec<_>>().join(" "),
        }),
        "timeout" => {
            let Some(login) = login(words.next()) else {
                return usage;
            };
            let mut reason: Vec<&str> = words.collect();
            let time = reason.first().and_then(|w| seconds(w));
            if time.is_some() {
                reason.remove(0);
            }
            match time.unwrap_or(DEFAULT_TIMEOUT) {
                /* A ban without a duration is permanent. */
                0 => usage,
                seconds => Command::Ban {
                    login,
                    seconds,
                    reason: reason.join(" "),
                },
            }
        }
        _ => Command::Unsupported(name),
    }
}

/// The `POST /moderation/bans` body; `seconds` 0 bans for good. `None` for
/// something that is not a user id.
pub fn ban_body(user_id: &str, seconds: u32, reason: &str) -> Option<String> {
    if user_id.is_empty() || !user_id.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    let mut data = Map::new();
    data.insert("user_id".into(), user_id.into());
    if seconds > 0 {
        data.insert("duration".into(), seconds.min(MAX_TIMEOUT).into());
    }
    if !reason.is_empty() {
        let reason: String = reason.chars().take(MAX_REASON_CHARS).collect();
        data.insert("reason".into(), reason.into());
    }
    Some(json!({ "data": data }).to_string())
}

/// The id and display name in a `GET /users?login=` answer.
pub fn parse_user(json: &str) -> Option<(String, String)> {
    let root: Value = serde_json::from_str(json).ok()?;
    let user = root["data"].get(0)?;
    Some((
        user["id"].as_str().filter(|id| !id.is_empty())?.to_owned(),
        user["display_name"].as_str().unwrap_or("").to_owned(),
    ))
}

/// Why Helix refused, in Twitch's words; empty when it didn't say.
pub fn helix_error(json: &str) -> String {
    serde_json::from_str::<Value>(json)
        .ok()
        .and_then(|v| v["message"].as_str().map(str::to_owned))
        .unwrap_or_default()
}

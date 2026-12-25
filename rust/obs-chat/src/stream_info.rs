//! Stream info at the top of the Chat dock (DRO-BS): the channel's title
//! and category (Helix `GET /channels`), whether it is live with how many
//! viewers since when (`GET /streams`), category search
//! (`GET /search/categories`) and the body that edits the title and
//! category (`PATCH /channels`, scope `channel:manage:broadcast`).

use serde_json::{Map, Value};

/// Twitch's limit on a stream title, in characters.
pub const MAX_TITLE_CHARS: usize = 140;

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ChannelInfo {
    pub title: String,
    pub category: String,
    pub category_id: String,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct LiveInfo {
    pub viewers: u64,
    /// When the stream started, in seconds since 1970 (UTC).
    pub started_unix: i64,
}

fn first(json: &str) -> Option<Value> {
    let root: Value = serde_json::from_str(json).ok()?;
    root.get("data")?.as_array()?.first().cloned()
}

fn string(v: &Value, key: &str) -> String {
    v.get(key).and_then(Value::as_str).unwrap_or("").to_owned()
}

/// The channel's title and category; `None` without a channel.
pub fn parse_channel(json: &str) -> Option<ChannelInfo> {
    let c = first(json)?;
    Some(ChannelInfo {
        title: string(&c, "title"),
        category: string(&c, "game_name"),
        category_id: string(&c, "game_id"),
    })
}

/// The live stream's viewers and start; `None` when offline (Helix sends
/// an empty list).
pub fn parse_stream(json: &str) -> Option<LiveInfo> {
    let s = first(json)?;
    Some(LiveInfo {
        viewers: s.get("viewer_count").and_then(Value::as_u64).unwrap_or(0),
        started_unix: parse_rfc3339(s.get("started_at")?.as_str()?)?,
    })
}

fn days_from_civil(year: i64, month: i64, day: i64) -> i64 {
    // Howard Hinnant's days_from_civil.
    let y = if month <= 2 { year - 1 } else { year };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let mp = (month + 9) % 12;
    let doy = (153 * mp + 2) / 5 + day - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146_097 + doe - 719_468
}

/// A UTC RFC 3339 time as Helix writes it (`2026-12-16T15:04:05Z`, maybe
/// with fractional seconds), in seconds since 1970.
pub fn parse_rfc3339(text: &str) -> Option<i64> {
    let text = text.strip_suffix('Z')?;
    let (date, time) = text.split_once('T')?;
    let time = time.split('.').next()?;
    let mut d = date.splitn(3, '-').map(|p| p.parse::<i64>().ok());
    let (year, month, day) = (d.next()??, d.next()??, d.next()??);
    let mut t = time.splitn(3, ':').map(|p| p.parse::<i64>().ok());
    let (hour, minute, second) = (t.next()??, t.next()??, t.next()??);
    let valid = (1..=12).contains(&month)
        && (1..=31).contains(&day)
        && (0..24).contains(&hour)
        && (0..60).contains(&minute)
        && (0..=60).contains(&second);
    valid.then(|| days_from_civil(year, month, day) * 86_400 + hour * 3600 + minute * 60 + second)
}

/// Box art at a size that is sharp in the search list. Helix sends a fixed
/// size or a `{width}x{height}` template; anything not on Twitch's image
/// host is dropped.
fn box_art(url: &str) -> String {
    let end = url
        .rfind('-')
        .filter(|_| url.starts_with("https://static-cdn.jtvnw.net/") && url.ends_with(".jpg"));
    end.map_or_else(String::new, |i| format!("{}-104x144.jpg", &url[..i]))
}

/// Category search results as (id, name, box art URL or empty), skipping
/// incomplete ones.
pub fn parse_categories(json: &str) -> Vec<(String, String, String)> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    root.get("data")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .map(|c| {
            let art = box_art(&string(c, "box_art_url"));
            (string(c, "id"), string(c, "name"), art)
        })
        .filter(|(id, name, _)| !id.is_empty() && !name.is_empty())
        .collect()
}

/// The `PATCH /channels` body for a new title and, unless `category_id`
/// is empty, category. `None` for an empty or too long title.
pub fn channel_update_body(title: &str, category_id: &str) -> Option<String> {
    let title = title.trim();
    if title.is_empty() || title.chars().count() > MAX_TITLE_CHARS {
        return None;
    }
    let mut body = Map::new();
    if !category_id.is_empty() {
        body.insert("game_id".to_owned(), Value::from(category_id));
    }
    body.insert("title".to_owned(), Value::from(title));
    serde_json::to_string(&Value::Object(body)).ok()
}

/// How many of the newest followers the Activity feed shows on its first
/// look, so it is never blank and shows it is working.
pub const RECENT_FOLLOWS_ON_START: usize = 5;

/// The followers in a `GET /channels/followers` answer (newest first) who
/// followed after `*newest`, oldest first, with when they followed (seconds
/// since 1970), and moves `*newest` to the newest follow. With no `*newest`
/// yet it returns the newest few as recent history (none on a channel
/// without followers, which then starts counting from 0 so its first
/// follower still shows). An answer that is not a follower list changes
/// nothing.
pub fn new_follows(json: &str, newest: &mut Option<i64>) -> Vec<(String, i64)> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    let Some(data) = root.get("data").and_then(Value::as_array) else {
        return Vec::new();
    };
    let mut follows: Vec<(String, i64)> = data
        .iter()
        .filter_map(|f| {
            let at = parse_rfc3339(f.get("followed_at")?.as_str()?)?;
            Some((string(f, "user_name"), at))
        })
        .filter(|(name, _)| !name.is_empty())
        .collect();
    follows.sort_by_key(|(_, at)| *at);
    let latest = follows.last().map_or(0, |(_, at)| *at);
    match newest.replace(latest.max(newest.unwrap_or(0))) {
        None => {
            let skip = follows.len().saturating_sub(RECENT_FOLLOWS_ON_START);
            follows.into_iter().skip(skip).collect()
        }
        Some(since) => follows.into_iter().filter(|(_, at)| *at > since).collect(),
    }
}

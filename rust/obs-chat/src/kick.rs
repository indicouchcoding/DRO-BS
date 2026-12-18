//! Kick chat, read-only, over Kick's public Pusher WebSocket (the one
//! kick.com's own page uses; no sign-in). Kick's events become the same
//! [`ChatEvent`]s Twitch chat gives, so the dock shows them the same way.

use serde_json::Value;

use crate::emotes::{Provider, ThirdPartyEmote};
use crate::{ChatEvent, EventKind, Segment};

/// Kick's Pusher app (cluster us2).
pub const PUSHER_URL: &str = "wss://ws-us2.pusher.com/app/32cbd69e4b950bf97679?protocol=7&client=js&version=8.4.0&flash=false";
pub const PING: &str = r#"{"event":"pusher:ping","data":{}}"#;
pub const PONG: &str = r#"{"event":"pusher:pong","data":{}}"#;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum KickFrame {
    /// Say hello back by subscribing; ping after `activity_timeout` seconds
    /// of quiet.
    Connected {
        activity_timeout: u64,
    },
    Ping,
    Pong,
    Subscribed,
    Error(String),
    Chat(Box<ChatEvent>, Vec<Segment>),
    Other,
}

/// What a user typed for Kick: a channel name, or a chatroom id when the
/// name lookup is blocked.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum KickTarget {
    Slug(String),
    Chatroom(String),
}

pub fn subscribe(chatroom_id: &str) -> String {
    format!(
        r#"{{"event":"pusher:subscribe","data":{{"auth":"","channel":"chatrooms.{chatroom_id}.v2"}}}}"#
    )
}

/// The chatroom id in a `kick.com/api/v2/channels/{slug}` answer.
pub fn chatroom_id(json: &str) -> Option<String> {
    let root: Value = serde_json::from_str(json).ok()?;
    root["chatroom"]["id"].as_u64().map(|id| id.to_string())
}

/// A channel name (`xqc`, a kick.com URL) or a chatroom id (digits).
pub fn normalize_kick(typed: &str) -> Option<KickTarget> {
    let mut t = typed.trim();
    for prefix in ["https://", "http://", "www."] {
        t = t.strip_prefix(prefix).unwrap_or(t);
    }
    t = t.strip_prefix("kick.com/").unwrap_or(t);
    let t = t.split(['?', '#', '/']).next().unwrap_or_default();
    if t.is_empty() || t.len() > 40 {
        return None;
    }
    if t.bytes().all(|b| b.is_ascii_digit()) {
        return Some(KickTarget::Chatroom(t.to_owned()));
    }
    t.bytes()
        .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
        .then(|| KickTarget::Slug(t.to_ascii_lowercase()))
}

fn text(v: &Value, key: &str) -> String {
    v.get(key)
        .and_then(Value::as_str)
        .unwrap_or_default()
        .to_owned()
}

/// One Pusher message from Kick.
pub fn parse_kick(json: &str) -> KickFrame {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return KickFrame::Other;
    };
    /* Pusher sends `data` as a JSON string (sometimes as an object). */
    let data = match &root["data"] {
        Value::String(s) => serde_json::from_str(s).unwrap_or(Value::Null),
        other => other.clone(),
    };
    let event = root["event"].as_str().unwrap_or_default();
    let mut e = ChatEvent::default();
    match event {
        "pusher:connection_established" => {
            return KickFrame::Connected {
                activity_timeout: data["activity_timeout"].as_u64().unwrap_or(120),
            };
        }
        "pusher:ping" => return KickFrame::Ping,
        "pusher:pong" => return KickFrame::Pong,
        "pusher_internal:subscription_succeeded" => return KickFrame::Subscribed,
        "pusher:error" => return KickFrame::Error(text(&data, "message")),
        r"App\Events\ChatMessageEvent" => return message(&data),
        r"App\Events\MessageDeletedEvent" => {
            e.kind = EventKind::Delete;
            e.id = text(&data["message"], "id");
        }
        r"App\Events\UserBannedEvent" => {
            e.kind = EventKind::ClearUser;
            e.login = format!("kick:{}", text(&data["user"], "slug"));
        }
        r"App\Events\ChatroomClearEvent" => e.kind = EventKind::ClearAll,
        r"App\Events\SubscriptionEvent" => {
            e.kind = EventKind::Sub;
            e.display = text(&data, "username");
            e.months = data["months"].as_u64().unwrap_or(1);
        }
        r"App\Events\GiftedSubscriptionsEvent" => {
            let gifted: Vec<&str> = data["gifted_usernames"]
                .as_array()
                .map(|a| a.iter().filter_map(Value::as_str).collect())
                .unwrap_or_default();
            e.display = text(&data, "gifter_username");
            e.count = gifted.len() as u64;
            if let [one] = gifted.as_slice() {
                e.kind = EventKind::Gift;
                e.recipient = (*one).to_owned();
            } else {
                e.kind = EventKind::GiftBomb;
            }
        }
        r"App\Events\StreamHostEvent" => {
            e.kind = EventKind::Raid;
            e.display = text(&data, "host_username");
            e.count = data["number_viewers"].as_u64().unwrap_or(0);
        }
        _ => return KickFrame::Other,
    }
    KickFrame::Chat(Box::new(e), Vec::new())
}

fn message(data: &Value) -> KickFrame {
    let sender = &data["sender"];
    let identity = &sender["identity"];
    let content = text(data, "content");
    let segments = split_emotes(&content);
    let mut e = ChatEvent {
        kind: EventKind::Message,
        id: text(data, "id"),
        login: format!("kick:{}", text(sender, "slug")),
        display: text(sender, "username"),
        color: text(identity, "color"),
        ..ChatEvent::default()
    };
    e.text = segments
        .iter()
        .map(|s| match s {
            Segment::Text(t) => t.as_str(),
            Segment::ThirdParty(emote) => emote.name.as_str(),
            Segment::Emote { name, .. } => name.as_str(),
        })
        .collect();
    e.badges = identity["badges"]
        .as_array()
        .map(|b| {
            b.iter()
                .map(|b| text(b, "type"))
                .filter(|t| !t.is_empty())
                .collect()
        })
        .unwrap_or_default();
    KickFrame::Chat(Box::new(e), segments)
}

/// Kick writes emotes as `[emote:ID:NAME]` in the text.
fn split_emotes(content: &str) -> Vec<Segment> {
    let mut out = Vec::new();
    let mut plain = String::new();
    let mut rest = content;
    while let Some(start) = rest.find("[emote:") {
        let after = &rest[start + 7..];
        let parsed = after.find(']').and_then(|end| {
            let (id, name) = after[..end].split_once(':')?;
            (!id.is_empty() && id.bytes().all(|b| b.is_ascii_digit()) && !name.is_empty())
                .then_some((id, name, end))
        });
        let Some((id, name, end)) = parsed else {
            plain.push_str(&rest[..start + 7]);
            rest = after;
            continue;
        };
        plain.push_str(&rest[..start]);
        if !plain.is_empty() {
            out.push(Segment::Text(std::mem::take(&mut plain)));
        }
        out.push(Segment::ThirdParty(ThirdPartyEmote {
            provider: Provider::Kick,
            id: id.to_owned(),
            name: name.to_owned(),
            url: format!("https://files.kick.com/emotes/{id}/fullsize"),
            animated: false,
            zero_width: false,
        }));
        rest = &after[end + 1..];
    }
    plain.push_str(rest);
    if !plain.is_empty() {
        out.push(Segment::Text(plain));
    }
    out
}

//! Kick chat (read-only) over Kick's public Pusher WebSocket: what the
//! dock sends, and Kick's events as the same chat events Twitch gives.

use obs_chat::kick::{KickFrame, KickTarget, chatroom_id, normalize_kick, parse_kick, subscribe};
use obs_chat::{EventKind, Segment};

fn pusher(event: &str, data: &str) -> String {
    serde_like(event, data)
}

/// Pusher sends `data` as a JSON string inside the JSON.
fn serde_like(event: &str, data: &str) -> String {
    let quote = |s: &str| s.replace('\\', "\\\\").replace('"', "\\\"");
    let (event, data) = (quote(event), quote(data));
    format!(r#"{{"event":"{event}","data":"{data}","channel":"chatrooms.1.v2"}}"#)
}

#[test]
fn session_frames() {
    let up = pusher(
        "pusher:connection_established",
        r#"{"socket_id":"1.2","activity_timeout":120}"#,
    );
    assert_eq!(
        parse_kick(&up),
        KickFrame::Connected {
            activity_timeout: 120
        }
    );
    assert_eq!(
        parse_kick(r#"{"event":"pusher:ping","data":{}}"#),
        KickFrame::Ping
    );
    assert_eq!(
        parse_kick(r#"{"event":"pusher:pong","data":{}}"#),
        KickFrame::Pong
    );
    assert_eq!(
        parse_kick(
            r#"{"event":"pusher_internal:subscription_succeeded","data":"{}","channel":"chatrooms.1.v2"}"#
        ),
        KickFrame::Subscribed
    );
    let error =
        r#"{"event":"pusher:error","data":{"code":4001,"message":"App key not in this cluster"}}"#;
    assert_eq!(
        parse_kick(error),
        KickFrame::Error("App key not in this cluster".into())
    );
    assert_eq!(parse_kick("garbage"), KickFrame::Other);
    assert_eq!(
        subscribe("27670567"),
        r#"{"event":"pusher:subscribe","data":{"auth":"","channel":"chatrooms.27670567.v2"}}"#
    );
}

#[test]
fn messages_with_emotes() {
    let msg = pusher(
        r"App\Events\ChatMessageEvent",
        r##"{"id":"9f1c","chatroom_id":1,"content":"hi [emote:37226:KEKW] there","type":"message","sender":{"id":42,"username":"Cool_Guy","slug":"cool-guy","identity":{"color":"#FF9D00","badges":[{"type":"moderator","text":"Moderator"}]}}}"##,
    );
    let KickFrame::Chat(e, segments) = parse_kick(&msg) else {
        panic!("not chat")
    };
    assert_eq!(e.kind, EventKind::Message);
    assert_eq!(
        (e.id.as_str(), e.login.as_str(), e.display.as_str()),
        ("9f1c", "kick:cool-guy", "Cool_Guy")
    );
    assert_eq!(e.color, "#FF9D00");
    assert_eq!(e.text, "hi KEKW there");
    assert_eq!(e.badges, ["moderator"]);
    assert!(e.user_id.is_empty(), "no 7TV lookups for Kick users");
    assert_eq!(segments.len(), 3);
    assert_eq!(segments[0], Segment::Text("hi ".into()));
    let Segment::ThirdParty(emote) = &segments[1] else {
        panic!("not an emote")
    };
    assert_eq!(emote.url, "https://files.kick.com/emotes/37226/fullsize");
    assert_eq!(emote.name, "KEKW");
    assert_eq!(segments[2], Segment::Text(" there".into()));

    let odd = pusher(
        r"App\Events\ChatMessageEvent",
        r#"{"id":"a","content":"[emote:x:bad] [emote:12:ok","sender":{"username":"A","slug":"a","identity":{}}}"#,
    );
    let KickFrame::Chat(e, segments) = parse_kick(&odd) else {
        panic!()
    };
    assert_eq!(e.text, "[emote:x:bad] [emote:12:ok");
    assert_eq!(
        segments,
        [Segment::Text("[emote:x:bad] [emote:12:ok".into())]
    );
}

#[test]
fn moderation_and_alerts() {
    let chat = |event: &str, data: &str| match parse_kick(&pusher(event, data)) {
        KickFrame::Chat(e, _) => e,
        other => panic!("{other:?}"),
    };
    let gone = chat(
        r"App\Events\MessageDeletedEvent",
        r#"{"id":"x","message":{"id":"9f1c"}}"#,
    );
    assert_eq!((gone.kind, gone.id.as_str()), (EventKind::Delete, "9f1c"));
    let banned = chat(
        r"App\Events\UserBannedEvent",
        r#"{"user":{"id":1,"username":"Bad","slug":"bad"}}"#,
    );
    assert_eq!(
        (banned.kind, banned.login.as_str()),
        (EventKind::ClearUser, "kick:bad")
    );
    assert_eq!(
        chat(r"App\Events\ChatroomClearEvent", "{}").kind,
        EventKind::ClearAll
    );

    let sub = chat(
        r"App\Events\SubscriptionEvent",
        r#"{"chatroom_id":1,"username":"Fan","months":3}"#,
    );
    assert_eq!(
        (sub.kind, sub.display.as_str(), sub.months),
        (EventKind::Sub, "Fan", 3)
    );
    let gifts = chat(
        r"App\Events\GiftedSubscriptionsEvent",
        r#"{"gifted_usernames":["a","b","c"],"gifter_username":"Santa"}"#,
    );
    assert_eq!(
        (gifts.kind, gifts.display.as_str(), gifts.count),
        (EventKind::GiftBomb, "Santa", 3)
    );
    let gift = chat(
        r"App\Events\GiftedSubscriptionsEvent",
        r#"{"gifted_usernames":["Lucky"],"gifter_username":"Santa"}"#,
    );
    assert_eq!(
        (gift.kind, gift.recipient.as_str()),
        (EventKind::Gift, "Lucky")
    );
    let host = chat(
        r"App\Events\StreamHostEvent",
        r#"{"host_username":"Pal","number_viewers":38}"#,
    );
    assert_eq!(
        (host.kind, host.display.as_str(), host.count),
        (EventKind::Raid, "Pal", 38)
    );
}

#[test]
fn channel_lookup_and_typed_channels() {
    assert_eq!(
        chatroom_id(r#"{"id":5,"slug":"x","chatroom":{"id":27670567,"slow_mode":false}}"#),
        Some("27670567".into())
    );
    assert_eq!(chatroom_id(r#"{"error":"blocked"}"#), None);
    assert_eq!(chatroom_id("<html>Just a moment...</html>"), None);

    assert_eq!(
        normalize_kick("  xQc "),
        Some(KickTarget::Slug("xqc".into()))
    );
    assert_eq!(
        normalize_kick("https://kick.com/Some-One?x=1"),
        Some(KickTarget::Slug("some-one".into()))
    );
    assert_eq!(
        normalize_kick("kick.com/a_b"),
        Some(KickTarget::Slug("a_b".into()))
    );
    assert_eq!(
        normalize_kick("27670567"),
        Some(KickTarget::Chatroom("27670567".into()))
    );
    assert_eq!(normalize_kick("bad name!"), None);
    assert_eq!(normalize_kick(""), None);
}

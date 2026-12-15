//! Twitch lines as chat events: messages, cheers, subs, gifts, raids,
//! moderation and keep-alive.

use obs_chat::{EventKind, Segment, parse_twitch, segments};

const PRIVMSG: &str = "@badge-info=subscriber/8;badges=moderator/1,subscriber/6;bits=100;\
color=#1E90FF;display-name=Some_User;emotes=25:0-4,12-16/1902:6-10;\
id=b34ccfc7-4977-403a-8a94-33c6bac34fb8;mod=1;room-id=1337;subscriber=1;\
tmi-sent-ts=1507246572675;turbo=0;user-id=1337;user-type=mod \
:some_user!some_user@some_user.tmi.twitch.tv PRIVMSG #channel :Kappa Keepo Kappa";

#[test]
fn a_chat_message() {
    let e = parse_twitch(PRIVMSG);
    assert_eq!(e.kind, EventKind::Message);
    assert_eq!(e.id, "b34ccfc7-4977-403a-8a94-33c6bac34fb8");
    assert_eq!(e.login, "some_user");
    assert_eq!(e.display, "Some_User");
    assert_eq!(e.color, "#1E90FF");
    assert_eq!(e.text, "Kappa Keepo Kappa");
    assert_eq!(e.badges, vec!["moderator", "subscriber"]);
    assert_eq!(e.bits, 100);
    assert!(!e.action);
    let emotes: Vec<_> = e
        .emotes
        .iter()
        .map(|m| (m.id.as_str(), m.start, m.end))
        .collect();
    assert_eq!(emotes, vec![("25", 0, 4), ("1902", 6, 10), ("25", 12, 16)]);
}

#[test]
fn display_name_and_color_fall_back() {
    let e = parse_twitch(":anon!anon@anon.tmi.twitch.tv PRIVMSG #c :hi");
    assert_eq!(e.kind, EventKind::Message);
    assert_eq!(e.display, "anon");
    assert_eq!(e.color, obs_chat::default_color("anon"));
    assert_eq!(e.bits, 0);
}

#[test]
fn me_actions() {
    let e = parse_twitch(":a!a@a PRIVMSG #c :\u{1}ACTION waves\u{1}");
    assert!(e.action);
    assert_eq!(e.text, "waves");
}

#[test]
fn splits_text_and_emotes_by_code_point() {
    let e = parse_twitch("@emotes=25:2-6 :a!a@a PRIVMSG #c :\u{1F600} Kappa \u{e9}!");
    assert_eq!(
        segments(&e.text, &e.emotes),
        vec![
            Segment::Text("\u{1F600} ".into()),
            Segment::Emote {
                id: "25".into(),
                name: "Kappa".into()
            },
            Segment::Text(" \u{e9}!".into()),
        ]
    );
    // Ranges past the end or overlapping are dropped, not panicked on.
    let e = parse_twitch("@emotes=25:0-4,3-8/9:40-50 :a!a@a PRIVMSG #c :Kappa hi");
    assert_eq!(
        segments(&e.text, &e.emotes),
        vec![
            Segment::Emote {
                id: "25".into(),
                name: "Kappa".into()
            },
            Segment::Text(" hi".into()),
        ]
    );
}

#[test]
fn resub() {
    let e = parse_twitch(
        "@badges=staff/1;color=#008000;display-name=ronni;emotes=;id=db25;login=ronni;\
msg-id=resub;msg-param-cumulative-months=6;msg-param-sub-plan=Prime;\
system-msg=ronni\\shas\\ssubscribed\\sfor\\s6\\smonths!;user-id=8 \
:tmi.twitch.tv USERNOTICE #dallas :Great stream -- keep it up!",
    );
    assert_eq!(e.kind, EventKind::Sub);
    assert_eq!(e.login, "ronni");
    assert_eq!(e.display, "ronni");
    assert_eq!(e.months, 6);
    assert_eq!(e.plan, "Prime");
    assert_eq!(e.text, "Great stream -- keep it up!");
    assert_eq!(e.system_text, "ronni has subscribed for 6 months!");
}

#[test]
fn first_sub_without_a_message() {
    let e = parse_twitch(
        "@display-name=New;login=new;msg-id=sub;msg-param-cumulative-months=1;\
msg-param-sub-plan=1000 :tmi.twitch.tv USERNOTICE #c",
    );
    assert_eq!(e.kind, EventKind::Sub);
    assert_eq!(e.months, 1);
    assert_eq!(e.plan, "1000");
    assert_eq!(e.text, "");
}

#[test]
fn gifts() {
    let e = parse_twitch(
        "@display-name=TWW2;login=tww2;msg-id=subgift;msg-param-months=1;\
msg-param-recipient-display-name=Mr_Woodchuck;msg-param-recipient-user-name=mr_woodchuck;\
msg-param-sub-plan=1000 :tmi.twitch.tv USERNOTICE #forstycup",
    );
    assert_eq!(e.kind, EventKind::Gift);
    assert_eq!(e.display, "TWW2");
    assert_eq!(e.recipient, "Mr_Woodchuck");
    assert_eq!(e.count, 1);

    let e = parse_twitch(
        "@display-name=Big;login=big;msg-id=submysterygift;msg-param-mass-gift-count=20;\
msg-param-sub-plan=1000 :tmi.twitch.tv USERNOTICE #c",
    );
    assert_eq!(e.kind, EventKind::GiftBomb);
    assert_eq!(e.count, 20);

    let e = parse_twitch(
        "@display-name=Anon;login=ananonymousgifter;msg-id=anonsubgift;\
msg-param-recipient-display-name=Lucky :tmi.twitch.tv USERNOTICE #c",
    );
    assert_eq!(e.kind, EventKind::Gift);
    assert_eq!(e.recipient, "Lucky");
}

#[test]
fn raid() {
    let e = parse_twitch(
        "@display-name=TestChannel;login=testchannel;msg-id=raid;\
msg-param-displayName=TestChannel;msg-param-login=testchannel;msg-param-viewerCount=15 \
:tmi.twitch.tv USERNOTICE #othertestchannel",
    );
    assert_eq!(e.kind, EventKind::Raid);
    assert_eq!(e.display, "TestChannel");
    assert_eq!(e.count, 15);
}

#[test]
fn other_usernotices_are_notices() {
    let e = parse_twitch(
        "@display-name=x;login=x;msg-id=announcement;system-msg=Announcement \
:tmi.twitch.tv USERNOTICE #c :Hello all",
    );
    assert_eq!(e.kind, EventKind::Notice);
    assert_eq!(e.text, "Hello all");
}

#[test]
fn moderation() {
    let e = parse_twitch("@target-user-id=1 :tmi.twitch.tv CLEARCHAT #c :ronni");
    assert_eq!(e.kind, EventKind::ClearUser);
    assert_eq!(e.login, "ronni");

    let e = parse_twitch(":tmi.twitch.tv CLEARCHAT #c");
    assert_eq!(e.kind, EventKind::ClearAll);

    let e =
        parse_twitch("@login=ronni;target-msg-id=abc-123 :tmi.twitch.tv CLEARMSG #c :bad words");
    assert_eq!(e.kind, EventKind::Delete);
    assert_eq!(e.id, "abc-123");
}

#[test]
fn keep_alive_and_connection() {
    let e = parse_twitch("PING :tmi.twitch.tv");
    assert_eq!(e.kind, EventKind::Ping);
    assert_eq!(e.text, "tmi.twitch.tv");

    assert_eq!(
        parse_twitch(":tmi.twitch.tv RECONNECT").kind,
        EventKind::Reconnect
    );
    assert_eq!(
        parse_twitch(":justinfan1!justinfan1@justinfan1.tmi.twitch.tv JOIN #c").kind,
        EventKind::Joined
    );
    let e = parse_twitch(
        "@msg-id=msg_channel_suspended :tmi.twitch.tv NOTICE #c :This channel does not exist or has been suspended.",
    );
    assert_eq!(e.kind, EventKind::Notice);
    assert_eq!(e.text, "This channel does not exist or has been suspended.");
    assert_eq!(
        parse_twitch(":tmi.twitch.tv 372 x :-").kind,
        EventKind::Other
    );
    assert_eq!(parse_twitch("").kind, EventKind::Other);
}

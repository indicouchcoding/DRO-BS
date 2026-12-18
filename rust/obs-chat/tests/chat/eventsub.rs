//! Twitch EventSub over WebSocket: session messages, the notifications the
//! Activity dock shows, and the subscriptions DRO-BS asks for.

use obs_chat::eventsub::{EventSub, parse, subscriptions};

fn note(kind: &str, version: &str, event: &str) -> String {
    format!(
        r#"{{"metadata":{{"message_id":"m-1","message_type":"notification","subscription_type":"{kind}","subscription_version":"{version}"}},"payload":{{"subscription":{{"type":"{kind}"}},"event":{event}}}}}"#
    )
}

#[test]
fn session_messages() {
    let welcome = r#"{"metadata":{"message_id":"w","message_type":"session_welcome"},"payload":{"session":{"id":"AQoQ","status":"connected","keepalive_timeout_seconds":10,"reconnect_url":null}}}"#;
    assert_eq!(
        parse(welcome).1,
        EventSub::Welcome {
            session_id: "AQoQ".into(),
            keepalive_secs: 10
        }
    );
    let keepalive =
        r#"{"metadata":{"message_id":"k","message_type":"session_keepalive"},"payload":{}}"#;
    assert_eq!(parse(keepalive).1, EventSub::Keepalive);
    let reconnect = r#"{"metadata":{"message_type":"session_reconnect"},"payload":{"session":{"id":"x","reconnect_url":"wss://eventsub.wss.twitch.tv?id=x"}}}"#;
    assert_eq!(
        parse(reconnect).1,
        EventSub::Reconnect {
            url: "wss://eventsub.wss.twitch.tv?id=x".into()
        }
    );
    let revoked = r#"{"metadata":{"message_type":"revocation"},"payload":{"subscription":{"type":"channel.follow","status":"authorization_revoked"}}}"#;
    assert_eq!(
        parse(revoked).1,
        EventSub::Revoked {
            kind: "channel.follow".into()
        }
    );
    assert_eq!(parse("nonsense").1, EventSub::Other);
    assert_eq!(parse(welcome).0, "w");
}

#[test]
fn follows_and_redemptions() {
    let follow = note(
        "channel.follow",
        "2",
        r#"{"user_name":"Cool_User","followed_at":"2026-12-18T20:00:00Z"}"#,
    );
    assert_eq!(
        parse(&follow),
        (
            "m-1".into(),
            EventSub::Follow {
                user: "Cool_User".into()
            }
        )
    );
    let redeem = note(
        "channel.channel_points_custom_reward_redemption.add",
        "1",
        r#"{"user_name":"Viewer","user_input":"play doom","reward":{"id":"r","title":"Pick a game","cost":5000}}"#,
    );
    assert_eq!(
        parse(&redeem).1,
        EventSub::Redemption {
            user: "Viewer".into(),
            reward: "Pick a game".into(),
            cost: 5000,
            input: "play doom".into()
        }
    );
}

#[test]
fn hype_trains_polls_and_predictions() {
    let begin = note(
        "channel.hype_train.begin",
        "2",
        r#"{"level":1,"total":137}"#,
    );
    assert_eq!(parse(&begin).1, EventSub::HypeTrainBegin { level: 1 });
    let end = note("channel.hype_train.end", "2", r#"{"level":4,"total":9001}"#);
    assert_eq!(parse(&end).1, EventSub::HypeTrainEnd { level: 4 });

    let poll = note(
        "channel.poll.begin",
        "1",
        r#"{"title":"Next game?","choices":[{"id":"a","title":"Doom"}]}"#,
    );
    assert_eq!(
        parse(&poll).1,
        EventSub::PollBegin {
            title: "Next game?".into()
        }
    );
    let poll_end = note(
        "channel.poll.end",
        "1",
        r#"{"title":"Next game?","status":"completed","choices":[{"id":"a","title":"Doom","votes":3},{"id":"b","title":"Quake","votes":7}]}"#,
    );
    assert_eq!(
        parse(&poll_end).1,
        EventSub::PollEnd {
            title: "Next game?".into(),
            winner: "Quake".into()
        }
    );
    let archived = note(
        "channel.poll.end",
        "1",
        r#"{"title":"x","status":"archived","choices":[]}"#,
    );
    assert_eq!(parse(&archived).1, EventSub::Other);

    let bet = note(
        "channel.prediction.begin",
        "1",
        r#"{"title":"Win?","outcomes":[{"id":"y","title":"Yes"}]}"#,
    );
    assert_eq!(
        parse(&bet).1,
        EventSub::PredictionBegin {
            title: "Win?".into()
        }
    );
    let bet_end = note(
        "channel.prediction.end",
        "1",
        r#"{"title":"Win?","status":"resolved","winning_outcome_id":"n","outcomes":[{"id":"y","title":"Yes"},{"id":"n","title":"No"}]}"#,
    );
    assert_eq!(
        parse(&bet_end).1,
        EventSub::PredictionEnd {
            title: "Win?".into(),
            winner: "No".into()
        }
    );
    let canceled = note(
        "channel.prediction.end",
        "1",
        r#"{"title":"Win?","status":"canceled","winning_outcome_id":"","outcomes":[]}"#,
    );
    assert_eq!(
        parse(&canceled).1,
        EventSub::PredictionEnd {
            title: "Win?".into(),
            winner: String::new()
        }
    );
}

#[test]
fn subscriptions_cover_what_activity_shows() {
    let bodies = subscriptions("141981764", "141981764", "AQoQ");
    let expect = [
        ("channel.follow", "2"),
        ("channel.channel_points_custom_reward_redemption.add", "1"),
        ("channel.hype_train.begin", "2"),
        ("channel.hype_train.end", "2"),
        ("channel.poll.begin", "1"),
        ("channel.poll.end", "1"),
        ("channel.prediction.begin", "1"),
        ("channel.prediction.end", "1"),
    ];
    assert_eq!(bodies.len(), expect.len());
    for (body, (kind, version)) in bodies.iter().zip(expect) {
        for part in [
            format!(r#""type":"{kind}""#),
            format!(r#""version":"{version}""#),
            r#""broadcaster_user_id":"141981764""#.to_owned(),
            r#""transport":{"method":"websocket","session_id":"AQoQ"}"#.to_owned(),
        ] {
            assert!(body.contains(&part), "{body} lacks {part}");
        }
        assert!(!body.contains('\n'));
    }
    assert!(bodies[0].contains(r#""moderator_user_id":"141981764""#));
}

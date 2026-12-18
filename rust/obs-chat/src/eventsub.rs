//! Twitch EventSub over WebSocket: the session messages that keep the
//! connection alive and the channel events the Activity dock shows.

use serde_json::{Value, json};

/// What one EventSub message means to DRO-BS.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum EventSub {
    Welcome {
        session_id: String,
        keepalive_secs: u64,
    },
    Keepalive,
    Reconnect {
        url: String,
    },
    Revoked {
        kind: String,
    },
    Follow {
        user: String,
    },
    Redemption {
        user: String,
        reward: String,
        cost: i64,
        input: String,
    },
    HypeTrainBegin {
        level: i64,
    },
    HypeTrainEnd {
        level: i64,
    },
    PollBegin {
        title: String,
    },
    PollEnd {
        title: String,
        winner: String,
    },
    PredictionBegin {
        title: String,
    },
    PredictionEnd {
        title: String,
        winner: String,
    },
    Other,
}

fn text(v: &Value, key: &str) -> String {
    v.get(key)
        .and_then(Value::as_str)
        .unwrap_or_default()
        .to_owned()
}

/// The message id (for dropping duplicates) and what the message says.
pub fn parse(json: &str) -> (String, EventSub) {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return (String::new(), EventSub::Other);
    };
    let meta = &root["metadata"];
    let id = text(meta, "message_id");
    let payload = &root["payload"];
    let event = match meta["message_type"].as_str().unwrap_or_default() {
        "session_welcome" => EventSub::Welcome {
            session_id: text(&payload["session"], "id"),
            keepalive_secs: payload["session"]["keepalive_timeout_seconds"]
                .as_u64()
                .unwrap_or(10),
        },
        "session_keepalive" => EventSub::Keepalive,
        "session_reconnect" => EventSub::Reconnect {
            url: text(&payload["session"], "reconnect_url"),
        },
        "revocation" => EventSub::Revoked {
            kind: text(&payload["subscription"], "type"),
        },
        "notification" => notification(
            meta["subscription_type"].as_str().unwrap_or_default(),
            &payload["event"],
        ),
        _ => EventSub::Other,
    };
    (id, event)
}

fn notification(kind: &str, e: &Value) -> EventSub {
    let level = || e["level"].as_i64().unwrap_or(1);
    match kind {
        "channel.follow" => EventSub::Follow {
            user: text(e, "user_name"),
        },
        "channel.channel_points_custom_reward_redemption.add" => EventSub::Redemption {
            user: text(e, "user_name"),
            reward: text(&e["reward"], "title"),
            cost: e["reward"]["cost"].as_i64().unwrap_or(0),
            input: text(e, "user_input"),
        },
        "channel.hype_train.begin" => EventSub::HypeTrainBegin { level: level() },
        "channel.hype_train.end" => EventSub::HypeTrainEnd { level: level() },
        "channel.poll.begin" => EventSub::PollBegin {
            title: text(e, "title"),
        },
        "channel.poll.end" if e["status"] == "archived" => EventSub::Other,
        "channel.poll.end" => {
            let winner = e["choices"]
                .as_array()
                .and_then(|c| c.iter().max_by_key(|c| c["votes"].as_i64().unwrap_or(0)))
                .map(|c| text(c, "title"))
                .unwrap_or_default();
            EventSub::PollEnd {
                title: text(e, "title"),
                winner,
            }
        }
        "channel.prediction.begin" => EventSub::PredictionBegin {
            title: text(e, "title"),
        },
        "channel.prediction.end" => {
            let won = text(e, "winning_outcome_id");
            let winner = e["outcomes"]
                .as_array()
                .and_then(|o| {
                    o.iter()
                        .find(|o| !won.is_empty() && o["id"] == won.as_str())
                })
                .map(|o| text(o, "title"))
                .unwrap_or_default();
            EventSub::PredictionEnd {
                title: text(e, "title"),
                winner,
            }
        }
        _ => EventSub::Other,
    }
}

/// The (type, version) pairs DRO-BS subscribes to, in order.
pub const SUBSCRIPTIONS: [(&str, &str); 8] = [
    ("channel.follow", "2"),
    ("channel.channel_points_custom_reward_redemption.add", "1"),
    ("channel.hype_train.begin", "2"),
    ("channel.hype_train.end", "2"),
    ("channel.poll.begin", "1"),
    ("channel.poll.end", "1"),
    ("channel.prediction.begin", "1"),
    ("channel.prediction.end", "1"),
];

/// One Helix `POST /eventsub/subscriptions` body per subscription.
pub fn subscriptions(broadcaster_id: &str, user_id: &str, session_id: &str) -> Vec<String> {
    SUBSCRIPTIONS
        .iter()
        .map(|(kind, version)| {
            let mut condition = json!({ "broadcaster_user_id": broadcaster_id });
            if *kind == "channel.follow" {
                condition["moderator_user_id"] = json!(user_id);
            }
            json!({
                "type": kind,
                "version": version,
                "condition": condition,
                "transport": { "method": "websocket", "session_id": session_id },
            })
            .to_string()
        })
        .collect()
}

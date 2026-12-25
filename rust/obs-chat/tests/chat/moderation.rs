//! Typed chat commands (Twitch no longer runs "/raid" and the rest when an
//! app sends them as chat, so DRO-BS reads them itself), and the requests
//! and answers of the Helix calls that replace them.

use obs_chat::moderation::{Command, ban_body, command, helix_error, parse_user};

fn ban(who: &str, seconds: u32, reason: &str) -> Command {
    Command::Ban {
        login: who.into(),
        seconds,
        reason: reason.into(),
    }
}

#[test]
fn chat_is_not_a_command() {
    for text in [
        "hello",
        "",
        "/",
        "/ raid",
        "a /raid b",
        "/me waves",
        "//",
        "/ME waves",
        "./x",
    ] {
        assert_eq!(command(text), Command::None, "{text}");
    }
}

#[test]
fn raids() {
    assert_eq!(
        command("/raid Cool_Streamer"),
        Command::Raid("cool_streamer".into())
    );
    assert_eq!(command("  /RAID @Pal  "), Command::Raid("pal".into()));
    assert_eq!(
        command("/raid https://www.twitch.tv/pal"),
        Command::Raid("pal".into())
    );
    assert_eq!(command("/unraid"), Command::CancelRaid);
    assert_eq!(command("/raid"), Command::Usage("raid".into()));
    assert_eq!(command("/raid not a name!"), Command::Usage("raid".into()));
}

#[test]
fn bans_and_timeouts() {
    assert_eq!(command("/ban @Bad_Bot"), ban("bad_bot", 0, ""));
    assert_eq!(
        command("/ban bad spam and links"),
        ban("bad", 0, "spam and links")
    );
    assert_eq!(command("/timeout bad"), ban("bad", 600, ""));
    assert_eq!(command("/timeout bad 30"), ban("bad", 30, ""));
    assert_eq!(
        command("/timeout bad 5m calm down"),
        ban("bad", 300, "calm down")
    );
    assert_eq!(command("/timeout bad 1d"), ban("bad", 86_400, ""));
    // Twitch's longest timeout is two weeks.
    assert_eq!(command("/timeout bad 9w"), ban("bad", 1_209_600, ""));
    // Zero would be a permanent ban: never from /timeout.
    assert_eq!(command("/timeout bad 0"), Command::Usage("timeout".into()));
    assert_eq!(command("/timeout bad 0m"), Command::Usage("timeout".into()));
    // Not a time: the default time, and it is the reason.
    assert_eq!(
        command("/timeout bad being rude"),
        ban("bad", 600, "being rude")
    );
    assert_eq!(command("/unban bad"), Command::Unban("bad".into()));
    assert_eq!(command("/untimeout bad"), Command::Unban("bad".into()));
    assert_eq!(command("/ban"), Command::Usage("ban".into()));
    assert_eq!(command("/clear"), Command::Clear);
    assert_eq!(command("/slow 30"), Command::Unsupported("slow".into()));
}

#[test]
fn ban_bodies() {
    assert_eq!(
        ban_body("42", 0, "").as_deref(),
        Some(r#"{"data":{"user_id":"42"}}"#)
    );
    assert_eq!(
        ban_body("42", 60, "a \"b\"").as_deref(),
        Some(r#"{"data":{"duration":60,"reason":"a \"b\"","user_id":"42"}}"#)
    );
    assert_eq!(ban_body("", 0, ""), None);
    assert_eq!(ban_body("4&2", 0, ""), None);
    let long = ban_body("42", 0, &"é".repeat(900)).unwrap();
    assert_eq!(long.matches('é').count(), 500);
}

#[test]
fn users_and_errors() {
    let json = r#"{"data":[{"id":"42","login":"pal","display_name":"Pal"}]}"#;
    assert_eq!(parse_user(json), Some(("42".into(), "Pal".into())));
    assert_eq!(parse_user(r#"{"data":[]}"#), None);
    assert_eq!(parse_user("x"), None);
    let error = r#"{"error":"Bad Request","status":400,"message":"The user is already banned."}"#;
    assert_eq!(helix_error(error), "The user is already banned.");
    assert_eq!(helix_error("<html>"), "");
}

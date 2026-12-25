//! Stream info at the top of the Chat dock: Helix's channel, stream and
//! category search answers, and the body that edits the title and category.

use obs_chat::stream_info::{
    channel_update_body, new_follows, parse_categories, parse_channel, parse_rfc3339, parse_stream,
};

#[test]
fn channel_title_and_category() {
    let json = r#"{"data":[{"broadcaster_id":"141981764","broadcaster_login":"indli",
        "game_id":"509658","game_name":"Just Chatting","title":"late night chill",
        "tags":[]}]}"#;
    let info = parse_channel(json).unwrap();
    assert_eq!(info.title, "late night chill");
    assert_eq!(info.category, "Just Chatting");
    assert_eq!(info.category_id, "509658");
    assert!(parse_channel(r#"{"data":[]}"#).is_none());
    assert!(parse_channel("nope").is_none());
}

#[test]
fn live_stream_viewers_and_start() {
    let json = r#"{"data":[{"id":"1","user_id":"141981764","type":"live","viewer_count":38,
        "started_at":"2026-12-16T15:04:05Z","title":"t"}],"pagination":{}}"#;
    let live = parse_stream(json).unwrap();
    assert_eq!(live.viewers, 38);
    assert_eq!(live.started_unix, 1_797_433_445);
    /* Offline: Helix answers an empty list. */
    assert!(parse_stream(r#"{"data":[],"pagination":{}}"#).is_none());
}

#[test]
fn rfc3339_times() {
    assert_eq!(parse_rfc3339("1970-01-01T00:00:00Z"), Some(0));
    assert_eq!(parse_rfc3339("2000-02-29T12:00:00Z"), Some(951_825_600));
    assert_eq!(
        parse_rfc3339("2026-12-16T15:04:05.123Z"),
        Some(1_797_433_445)
    );
    assert_eq!(parse_rfc3339("2026-13-01T00:00:00Z"), None);
    assert_eq!(parse_rfc3339("yesterday"), None);
}

#[test]
fn category_search_results() {
    let json = r#"{"data":[
        {"id":"509658","name":"Just Chatting","box_art_url":"https://static-cdn.jtvnw.net/ttv-boxart/509658-52x72.jpg"},
        {"id":"33214","name":"Fortnite","box_art_url":"https://static-cdn.jtvnw.net/ttv-boxart/33214-{width}x{height}.jpg"},
        {"id":"1","name":"Odd","box_art_url":"https://evil.example/1-52x72.jpg"},
        {"id":"2","name":"None"},{"id":"","name":"Broken"}]}"#;
    let art = |id: &str| format!("https://static-cdn.jtvnw.net/ttv-boxart/{id}-104x144.jpg");
    let want = [
        ("509658", "Just Chatting", art("509658")),
        ("33214", "Fortnite", art("33214")),
        ("1", "Odd", String::new()),
        ("2", "None", String::new()),
    ];
    assert_eq!(
        parse_categories(json),
        want.map(|(id, name, art)| (id.to_owned(), name.to_owned(), art))
    );
    assert!(parse_categories("{}").is_empty());
}

#[test]
fn update_body_checks_the_title() {
    assert_eq!(
        channel_update_body("new \"title\"", "509658").as_deref(),
        Some(r#"{"game_id":"509658","title":"new \"title\""}"#)
    );
    /* No category chosen: only the title changes. */
    assert_eq!(
        channel_update_body("t", "").as_deref(),
        Some(r#"{"title":"t"}"#)
    );
    assert!(channel_update_body("   ", "1").is_none());
    /* Twitch allows 140 characters. */
    assert!(channel_update_body(&"x".repeat(141), "1").is_none());
    assert!(channel_update_body(&"é".repeat(140), "1").is_some());
}

const FOLLOWERS: &str = r#"{"total":3,"data":[
  {"user_id":"3","user_login":"cara","user_name":"Cara","followed_at":"2026-12-16T15:10:00Z"},
  {"user_id":"2","user_login":"bo","user_name":"Bo","followed_at":"2026-12-16T15:05:00Z"},
  {"user_id":"1","user_login":"al","user_name":"Al","followed_at":"2026-12-16T15:00:00Z"}
],"pagination":{}}"#;

#[test]
fn the_first_follower_list_brings_the_newest_few() {
    /* The feed shows recent follows at once, so it is never blank. */
    let mut newest = None;
    let first = new_follows(FOLLOWERS, &mut newest);
    let names: Vec<_> = first.iter().map(|(n, _)| n.as_str()).collect();
    assert_eq!(names, ["Al", "Bo", "Cara"]);
    assert_eq!(first[2].1, parse_rfc3339("2026-12-16T15:10:00Z").unwrap());
    assert_eq!(newest, parse_rfc3339("2026-12-16T15:10:00Z"));
}

#[test]
fn a_channel_without_followers_still_sees_its_first() {
    let mut newest = None;
    assert!(new_follows(r#"{"data":[]}"#, &mut newest).is_empty());
    assert_eq!(newest, Some(0));
    let names: Vec<_> = new_follows(FOLLOWERS, &mut newest)
        .into_iter()
        .map(|(n, _)| n)
        .collect();
    assert_eq!(names, ["Al", "Bo", "Cara"]);
}

#[test]
fn later_lists_bring_only_new_follows_oldest_first() {
    let mut newest = parse_rfc3339("2026-12-16T15:00:00Z");
    let names: Vec<_> = new_follows(FOLLOWERS, &mut newest)
        .into_iter()
        .map(|(n, _)| n)
        .collect();
    assert_eq!(names, ["Bo", "Cara"]);
    assert_eq!(newest, parse_rfc3339("2026-12-16T15:10:00Z"));
    assert!(new_follows(FOLLOWERS, &mut newest).is_empty());
    /* An answer Twitch could not give keeps the baseline. */
    assert!(new_follows("{}", &mut newest).is_empty());
    assert_eq!(newest, parse_rfc3339("2026-12-16T15:10:00Z"));
}

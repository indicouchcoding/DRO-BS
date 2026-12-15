//! The channel the user types, and the anonymous login.

use obs_chat::{anonymous_login, default_color, normalize_channel};

#[test]
fn normalizes_what_people_paste() {
    assert_eq!(normalize_channel("IndiCouch").as_deref(), Some("indicouch"));
    assert_eq!(
        normalize_channel("  #indicouch ").as_deref(),
        Some("indicouch")
    );
    assert_eq!(
        normalize_channel("https://www.twitch.tv/IndiCouch").as_deref(),
        Some("indicouch")
    );
    assert_eq!(
        normalize_channel("twitch.tv/indicouch/videos?x=1").as_deref(),
        Some("indicouch")
    );
    assert_eq!(normalize_channel("@user_1").as_deref(), Some("user_1"));
    assert_eq!(normalize_channel(""), None);
    assert_eq!(normalize_channel("has space"), None);
    assert_eq!(normalize_channel("bad-dash"), None);
    assert_eq!(normalize_channel(&"a".repeat(26)), None);
    assert_eq!(normalize_channel("a\r\nJOIN #x"), None);
}

#[test]
fn anonymous_login_reads_without_an_account() {
    assert_eq!(
        anonymous_login("indicouch", 4242),
        "CAP REQ :twitch.tv/tags twitch.tv/commands\r\n\
         PASS SCHMOOPIIE\r\n\
         NICK justinfan4242\r\n\
         JOIN #indicouch\r\n"
    );
}

#[test]
fn default_colors_are_stable_and_from_twitchs_palette() {
    let a = default_color("someone");
    assert_eq!(a, default_color("someone"));
    assert_eq!(a, default_color("SomeOne"));
    assert!(a.starts_with('#') && a.len() == 7);
    let palette = [
        "#FF0000", "#0000FF", "#008000", "#B22222", "#FF7F50", "#9ACD32", "#FF4500", "#2E8B57",
        "#DAA520", "#D2691E", "#5F9EA0", "#1E90FF", "#FF69B4", "#8A2BE2", "#00FF7F",
    ];
    assert!(palette.contains(&a.as_str()));
    assert!(palette.contains(&default_color("").as_str()));
}

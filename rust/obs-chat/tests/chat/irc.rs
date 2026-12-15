//! IRCv3 lines: tags, prefix, command and parameters.

use obs_chat::{parse_irc, unescape_tag};

#[test]
fn parses_tags_prefix_command_and_trailing() {
    let m = parse_irc("@a=1;b=;c :nick!nick@host PRIVMSG #chan :hello there :)\r\n").unwrap();
    assert_eq!(m.tag("a"), Some("1"));
    assert_eq!(m.tag("b"), Some(""));
    assert_eq!(m.tag("c"), Some(""));
    assert_eq!(m.tag("d"), None);
    assert_eq!(m.prefix.as_deref(), Some("nick!nick@host"));
    assert_eq!(m.nick(), Some("nick"));
    assert_eq!(m.command, "PRIVMSG");
    assert_eq!(m.params, vec!["#chan", "hello there :)"]);
}

#[test]
fn parses_bare_commands() {
    let m = parse_irc("PING :tmi.twitch.tv").unwrap();
    assert_eq!(m.command, "PING");
    assert_eq!(m.params, vec!["tmi.twitch.tv"]);
    assert!(m.prefix.is_none());

    let m = parse_irc(":tmi.twitch.tv 001 justinfan1 :Welcome, GLHF!").unwrap();
    assert_eq!(m.command, "001");
    assert_eq!(m.params, vec!["justinfan1", "Welcome, GLHF!"]);
    assert_eq!(m.nick(), Some("tmi.twitch.tv"));

    let m = parse_irc(":tmi.twitch.tv RECONNECT").unwrap();
    assert_eq!(m.command, "RECONNECT");
    assert!(m.params.is_empty());
}

#[test]
fn rejects_empty_and_tag_only_lines() {
    assert!(parse_irc("").is_none());
    assert!(parse_irc("\r\n").is_none());
    assert!(parse_irc("@a=1").is_none());
    assert!(parse_irc(":prefix").is_none());
}

#[test]
fn unescapes_tag_values() {
    assert_eq!(
        unescape_tag(r"ronni\shas\ssubscribed!"),
        "ronni has subscribed!"
    );
    assert_eq!(unescape_tag(r"a\:b\\c\rd\ne"), "a;b\\c\rd\ne");
    assert_eq!(unescape_tag(r"trailing\"), "trailing");
    assert_eq!(unescape_tag(r"\x"), "x");
}

//! DROBS native chat: Twitch chat read over IRC without a browser source.
//!
//! Pure parsing, no I/O: the frontend (`frontend/docks/ChatDock.cpp.hpp`)
//! owns the socket and hands each line here. The same events drive the chat
//! dock and the alerts (subs, gifts, cheers, raids). The C ABI is in
//! [`ffi`].

pub mod emotes;
pub mod eventsub;
pub mod ffi;
pub mod kick;
pub mod moderation;
pub mod seventv;
pub mod stream_info;
pub mod twitch_auth;
pub mod websocket;

/// One IRCv3 line.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct IrcMessage {
    pub tags: Vec<(String, String)>,
    pub prefix: Option<String>,
    pub command: String,
    pub params: Vec<String>,
}

impl IrcMessage {
    /// A tag's unescaped value; "" for a tag without one.
    pub fn tag(&self, name: &str) -> Option<&str> {
        self.tags
            .iter()
            .find(|(k, _)| k == name)
            .map(|(_, v)| v.as_str())
    }

    /// A tag's value, or None when it is missing or empty.
    fn tag_value(&self, name: &str) -> Option<&str> {
        self.tag(name).filter(|v| !v.is_empty())
    }

    fn tag_number(&self, name: &str) -> u64 {
        self.tag(name).and_then(|v| v.parse().ok()).unwrap_or(0)
    }

    /// The nick in the prefix (`nick!user@host`), or the server name.
    pub fn nick(&self) -> Option<&str> {
        self.prefix
            .as_deref()
            .map(|p| p.split('!').next().unwrap_or(p))
    }

    fn param(&self, i: usize) -> &str {
        self.params.get(i).map_or("", String::as_str)
    }
}

/// Parses one IRCv3 line (with or without its CRLF); None for a line with
/// no command.
pub fn parse_irc(line: &str) -> Option<IrcMessage> {
    let mut rest = line.trim_end_matches(['\r', '\n']);
    let mut msg = IrcMessage::default();

    if let Some(after) = rest.strip_prefix('@') {
        let (tags, after) = after.split_once(' ')?;
        msg.tags = tags
            .split(';')
            .filter(|t| !t.is_empty())
            .map(|t| match t.split_once('=') {
                Some((k, v)) => (k.to_owned(), unescape_tag(v)),
                None => (t.to_owned(), String::new()),
            })
            .collect();
        rest = after.trim_start_matches(' ');
    }

    if let Some(after) = rest.strip_prefix(':') {
        let (prefix, after) = after.split_once(' ')?;
        msg.prefix = Some(prefix.to_owned());
        rest = after.trim_start_matches(' ');
    }

    let (command, mut rest) = rest.split_once(' ').unwrap_or((rest, ""));
    if command.is_empty() {
        return None;
    }
    msg.command = command.to_owned();

    loop {
        rest = rest.trim_start_matches(' ');
        if rest.is_empty() {
            break;
        }
        if let Some(trailing) = rest.strip_prefix(':') {
            msg.params.push(trailing.to_owned());
            break;
        }
        let (param, after) = rest.split_once(' ').unwrap_or((rest, ""));
        msg.params.push(param.to_owned());
        rest = after;
    }

    Some(msg)
}

/// Undoes IRCv3 tag escaping: `\s` space, `\:` semicolon, `\\`, `\r`, `\n`.
pub fn unescape_tag(value: &str) -> String {
    let mut out = String::with_capacity(value.len());
    let mut chars = value.chars();
    while let Some(ch) = chars.next() {
        if ch != '\\' {
            out.push(ch);
            continue;
        }
        match chars.next() {
            Some('s') => out.push(' '),
            Some(':') => out.push(';'),
            Some('r') => out.push('\r'),
            Some('n') => out.push('\n'),
            Some(other) => out.push(other),
            None => {}
        }
    }
    out
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum EventKind {
    #[default]
    Other,
    Ping,
    Reconnect,
    Joined,
    Message,
    Sub,
    Gift,
    GiftBomb,
    Raid,
    Notice,
    ClearUser,
    ClearAll,
    Delete,
    /// The channel's settings on join; carries `room_id`.
    RoomState,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Emote {
    pub id: String,
    pub start: usize,
    pub end: usize,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ChatEvent {
    pub kind: EventKind,
    pub id: String,
    pub login: String,
    pub display: String,
    pub color: String,
    pub text: String,
    pub system_text: String,
    pub badges: Vec<String>,
    /// `set/version` per badge (`subscriber/12`), for badge art.
    pub badge_versions: Vec<String>,
    pub emotes: Vec<Emote>,
    /// The channel's Twitch user id (`room-id`), for channel emotes.
    pub room_id: String,
    /// The chatter's Twitch user id (`user-id`), for 7TV cosmetics.
    pub user_id: String,
    pub action: bool,
    pub bits: u64,
    pub months: u64,
    pub count: u64,
    pub plan: String,
    pub recipient: String,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Segment {
    Text(String),
    Emote {
        id: String,
        name: String,
    },
    /// A 7TV, BetterTTV or FrankerFaceZ emote (see [`emotes::Catalog`]).
    ThirdParty(emotes::ThirdPartyEmote),
}

/// Turns one line from Twitch chat into an event; `Other` for anything the
/// dock does not show.
pub fn parse_twitch(line: &str) -> ChatEvent {
    let Some(msg) = parse_irc(line) else {
        return ChatEvent::default();
    };
    let mut e = ChatEvent::default();

    match msg.command.as_str() {
        "PING" => {
            e.kind = EventKind::Ping;
            e.text = msg.params.last().cloned().unwrap_or_default();
        }
        "RECONNECT" => e.kind = EventKind::Reconnect,
        "JOIN" => e.kind = EventKind::Joined,
        "ROOMSTATE" => {
            e.kind = EventKind::RoomState;
            e.room_id = msg.tag("room-id").unwrap_or("").to_owned();
        }
        "PRIVMSG" => {
            e.kind = EventKind::Message;
            e.login = msg.nick().unwrap_or("").to_owned();
            fill_user(&msg, &mut e);
            let text = msg.param(1);
            match text
                .strip_prefix("\u{1}ACTION ")
                .map(|t| t.strip_suffix('\u{1}').unwrap_or(t))
            {
                Some(action) => {
                    e.action = true;
                    e.text = action.to_owned();
                }
                None => e.text = text.to_owned(),
            }
            e.bits = msg.tag_number("bits");
        }
        "USERNOTICE" => {
            e.login = msg.tag("login").unwrap_or("").to_owned();
            fill_user(&msg, &mut e);
            e.text = msg.param(1).to_owned();
            e.system_text = msg.tag("system-msg").unwrap_or("").to_owned();
            e.plan = msg.tag("msg-param-sub-plan").unwrap_or("").to_owned();
            match msg.tag("msg-id").unwrap_or("") {
                "sub" | "resub" => {
                    e.kind = EventKind::Sub;
                    e.months = match msg.tag_number("msg-param-cumulative-months") {
                        0 => msg.tag_number("msg-param-months").max(1),
                        n => n,
                    };
                }
                "subgift" | "anonsubgift" => {
                    e.kind = EventKind::Gift;
                    e.recipient = msg
                        .tag_value("msg-param-recipient-display-name")
                        .or(msg.tag_value("msg-param-recipient-user-name"))
                        .unwrap_or("")
                        .to_owned();
                    e.count = 1;
                }
                "submysterygift" | "anonsubmysterygift" => {
                    e.kind = EventKind::GiftBomb;
                    e.count = msg.tag_number("msg-param-mass-gift-count");
                }
                "raid" => {
                    e.kind = EventKind::Raid;
                    if let Some(name) = msg.tag_value("msg-param-displayName") {
                        e.display = name.to_owned();
                    }
                    e.count = msg.tag_number("msg-param-viewerCount");
                }
                _ => e.kind = EventKind::Notice,
            }
        }
        "CLEARCHAT" => {
            if msg.params.len() > 1 {
                e.kind = EventKind::ClearUser;
                e.login = msg.param(1).to_owned();
            } else {
                e.kind = EventKind::ClearAll;
            }
        }
        "CLEARMSG" => {
            e.kind = EventKind::Delete;
            e.id = msg.tag("target-msg-id").unwrap_or("").to_owned();
            e.login = msg.tag("login").unwrap_or("").to_owned();
        }
        "NOTICE" => {
            e.kind = EventKind::Notice;
            e.text = msg.params.last().cloned().unwrap_or_default();
        }
        _ => {}
    }
    e
}

/// The id, name, color, badges and emotes a chatter's line carries.
fn fill_user(msg: &IrcMessage, e: &mut ChatEvent) {
    e.id = msg.tag("id").unwrap_or("").to_owned();
    e.display = msg.tag_value("display-name").unwrap_or(&e.login).to_owned();
    e.color = msg
        .tag_value("color")
        .map_or_else(|| default_color(&e.login), str::to_owned);
    e.badges = msg
        .tag_value("badges")
        .map(|b| {
            b.split(',')
                .filter_map(|b| b.split('/').next())
                .filter(|b| !b.is_empty())
                .map(str::to_owned)
                .collect()
        })
        .unwrap_or_default();
    e.badge_versions = msg
        .tag_value("badges")
        .map(|b| {
            b.split(',')
                .filter(|b| b.contains('/') && !b.starts_with('/'))
                .map(str::to_owned)
                .collect()
        })
        .unwrap_or_default();
    e.emotes = parse_emotes(msg.tag("emotes").unwrap_or(""));
    e.room_id = msg.tag("room-id").unwrap_or("").to_owned();
    e.user_id = msg.tag("user-id").unwrap_or("").to_owned();
}

/// `25:0-4,12-16/1902:6-10` as emotes in text order.
fn parse_emotes(tag: &str) -> Vec<Emote> {
    let mut emotes: Vec<Emote> = tag
        .split('/')
        .filter_map(|e| e.split_once(':'))
        .flat_map(|(id, ranges)| {
            ranges.split(',').filter_map(move |r| {
                let (a, b) = r.split_once('-')?;
                Some(Emote {
                    id: id.to_owned(),
                    start: a.parse().ok()?,
                    end: b.parse().ok()?,
                })
            })
        })
        .collect();
    emotes.sort_by_key(|e| e.start);
    emotes
}

/// Splits a message into text and emotes. Twitch counts emote positions in
/// code points (inclusive); a range that overlaps another or runs past the
/// text is ignored.
pub fn segments(text: &str, emotes: &[Emote]) -> Vec<Segment> {
    let chars: Vec<char> = text.chars().collect();
    let mut sorted: Vec<&Emote> = emotes.iter().collect();
    sorted.sort_by_key(|e| e.start);

    let mut out = Vec::new();
    let mut cursor = 0;
    for e in sorted {
        if e.start < cursor || e.start > e.end || e.end >= chars.len() {
            continue;
        }
        if e.start > cursor {
            out.push(Segment::Text(chars[cursor..e.start].iter().collect()));
        }
        out.push(Segment::Emote {
            id: e.id.clone(),
            name: chars[e.start..=e.end].iter().collect(),
        });
        cursor = e.end + 1;
    }
    if cursor < chars.len() {
        out.push(Segment::Text(chars[cursor..].iter().collect()));
    }
    out
}

/// The channel login in what someone typed: a name, `#name`, `@name` or a
/// twitch.tv URL. None if it is not a valid login (1-25 of a-z, 0-9, _).
pub fn normalize_channel(typed: &str) -> Option<String> {
    let lower = typed.trim().to_ascii_lowercase();
    let mut s = lower.as_str();
    for prefix in ["https://", "http://", "www.", "twitch.tv/"] {
        s = s.strip_prefix(prefix).unwrap_or(s);
    }
    let s = s.split(['/', '?']).next().unwrap_or("");
    let s = s.trim_start_matches(['#', '@']).to_owned();
    let valid = (1..=25).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_');
    valid.then_some(s)
}

/// What to send to read `channel` without an account: Twitch lets any
/// `justinfan<number>` read chat. Tags and commands bring names, colors,
/// emotes, subs, raids and moderation.
pub fn anonymous_login(channel: &str, number: u32) -> String {
    format!(
        "CAP REQ :twitch.tv/tags twitch.tv/commands\r\n\
         PASS SCHMOOPIIE\r\n\
         NICK justinfan{number}\r\n\
         JOIN #{channel}\r\n"
    )
}

/// The name color for a chatter who never picked one: one of Twitch's
/// default colors, the same for a name every time.
pub fn default_color(login: &str) -> String {
    const PALETTE: [&str; 15] = [
        "#FF0000", "#0000FF", "#008000", "#B22222", "#FF7F50", "#9ACD32", "#FF4500", "#2E8B57",
        "#DAA520", "#D2691E", "#5F9EA0", "#1E90FF", "#FF69B4", "#8A2BE2", "#00FF7F",
    ];
    let sum: usize = login
        .bytes()
        .map(|b| usize::from(b.to_ascii_lowercase()))
        .sum();
    PALETTE[sum % PALETTE.len()].to_owned()
}

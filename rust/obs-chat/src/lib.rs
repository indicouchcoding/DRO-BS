//! DROBS native chat: Twitch chat read over IRC without a browser source.
//!
//! Pure parsing, no I/O: the frontend (`frontend/docks/ChatDock.cpp.hpp`)
//! owns the socket and hands each line here. The same events drive the chat
//! dock and the alerts (subs, gifts, cheers, raids). The C ABI is in
//! [`ffi`].

pub mod ffi;

/// One IRCv3 line.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct IrcMessage {
    pub tags: Vec<(String, String)>,
    pub prefix: Option<String>,
    pub command: String,
    pub params: Vec<String>,
}

impl IrcMessage {
    pub fn tag(&self, _name: &str) -> Option<&str> {
        None
    }

    pub fn nick(&self) -> Option<&str> {
        None
    }
}

pub fn parse_irc(_line: &str) -> Option<IrcMessage> {
    None
}

pub fn unescape_tag(_value: &str) -> String {
    String::new()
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
    pub emotes: Vec<Emote>,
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
    Emote { id: String, name: String },
}

pub fn parse_twitch(_line: &str) -> ChatEvent {
    ChatEvent::default()
}

pub fn segments(_text: &str, _emotes: &[Emote]) -> Vec<Segment> {
    Vec::new()
}

pub fn normalize_channel(_typed: &str) -> Option<String> {
    None
}

pub fn anonymous_login(_channel: &str, _number: u32) -> String {
    String::new()
}

pub fn default_color(_login: &str) -> String {
    String::new()
}

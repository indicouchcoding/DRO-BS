//! Third-party emotes (7TV, BetterTTV, FrankerFaceZ) and Twitch badge art.
//!
//! The frontend downloads each service's JSON and hands it here; this module
//! keeps a catalog of what it found and turns a message into text and
//! emotes. No I/O: tests feed it the services' JSON shapes.
//!
//! Word matching follows Chatterino: a whitespace-separated word that is an
//! emote's exact name becomes that emote. When several services have the
//! same name, channel emotes win over global ones, and 7TV beats BetterTTV
//! beats FrankerFaceZ. Twitch's own emotes (from the `emotes` tag) are never
//! replaced.

use std::collections::HashMap;

use serde_json::Value;

use crate::{Emote, Segment};

/// Where an emote comes from.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Provider {
    SevenTv,
    Bttv,
    Ffz,
    /// Twitch's own emotes, listed only in the emote picker: Twitch marks
    /// them in each message itself.
    Twitch,
    /// Kick's emotes, which Kick marks in each message; never listed.
    Kick,
}

/// Whether an emote belongs to every channel or to the one being read.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Scope {
    Global,
    Channel,
}

/// One third-party emote.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ThirdPartyEmote {
    pub provider: Provider,
    pub id: String,
    pub name: String,
    /// The 1x image (about 28 px tall).
    pub url: String,
    pub animated: bool,
    /// Drawn on top of the emote before it (7TV's zero-width flag).
    pub zero_width: bool,
}

/// A Twitch badge's image and hover title.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct BadgeArt {
    pub url: String,
    pub title: String,
}

/// 7TV's zero-width flag (Chatterino: `SeventvEmoteFlag::ZeroWidth`).
const SEVENTV_ZERO_WIDTH: u64 = 1 << 8;

fn str_of<'a>(v: &'a Value, key: &str) -> Option<&'a str> {
    v.get(key).and_then(Value::as_str).filter(|s| !s.is_empty())
}

/// An emote name a chat word can be: no whitespace, not too long.
fn usable_name(name: &str) -> bool {
    !name.is_empty() && name.len() <= 100 && !name.chars().any(char::is_whitespace)
}

/// 7TV emotes in an emote set (`/v3/emote-sets/global`) or in a user's
/// active set (`/v3/users/twitch/{id}` -> `emote_set`).
pub fn parse_seventv(json: &str) -> Vec<ThirdPartyEmote> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    let set = root.get("emote_set").unwrap_or(&root);
    let Some(emotes) = set.get("emotes").and_then(Value::as_array) else {
        return Vec::new();
    };
    emotes
        .iter()
        .filter_map(|e| {
            let id = str_of(e, "id")?;
            let name = str_of(e, "name").filter(|n| usable_name(n))?;
            let data = e.get("data");
            let host = data
                .and_then(|d| str_of(d, "host").map(|_| d).or(Some(d)))
                .and_then(|d| d.get("host"))
                .and_then(|h| str_of(h, "url"));
            let base = host.map_or_else(
                || format!("https://cdn.7tv.app/emote/{id}"),
                |u| {
                    if let Some(rest) = u.strip_prefix("//") {
                        format!("https://{rest}")
                    } else {
                        u.to_owned()
                    }
                },
            );
            let flags = e.get("flags").and_then(Value::as_u64).unwrap_or(0);
            Some(ThirdPartyEmote {
                provider: Provider::SevenTv,
                id: id.to_owned(),
                name: name.to_owned(),
                url: format!("{base}/1x.webp"),
                animated: data
                    .and_then(|d| d.get("animated"))
                    .and_then(Value::as_bool)
                    .unwrap_or(false),
                zero_width: flags & SEVENTV_ZERO_WIDTH != 0,
            })
        })
        .collect()
}

fn bttv_emote(e: &Value) -> Option<ThirdPartyEmote> {
    let id = str_of(e, "id")?;
    let name = str_of(e, "code").filter(|n| usable_name(n))?;
    let animated = e.get("animated").and_then(Value::as_bool).unwrap_or(false)
        || str_of(e, "imageType") == Some("gif");
    Some(ThirdPartyEmote {
        provider: Provider::Bttv,
        id: id.to_owned(),
        name: name.to_owned(),
        url: format!("https://cdn.betterttv.net/emote/{id}/1x.webp"),
        animated,
        zero_width: false,
    })
}

/// BetterTTV global emotes (`/3/cached/emotes/global`, an array) or a
/// channel's (`/3/cached/users/twitch/{id}`: `channelEmotes` and
/// `sharedEmotes`).
pub fn parse_bttv(json: &str) -> Vec<ThirdPartyEmote> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    if let Some(list) = root.as_array() {
        return list.iter().filter_map(bttv_emote).collect();
    }
    ["channelEmotes", "sharedEmotes"]
        .iter()
        .filter_map(|k| root.get(*k).and_then(Value::as_array))
        .flatten()
        .filter_map(bttv_emote)
        .collect()
}

fn ffz_url(urls: Option<&Value>) -> Option<String> {
    let url = urls?.get("1").and_then(Value::as_str)?;
    Some(match url.strip_prefix("//") {
        Some(rest) => format!("https://{rest}"),
        None => url.to_owned(),
    })
}

/// FrankerFaceZ emotes: global (`/v1/set/global`: the sets in
/// `default_sets`) or a channel's (`/v1/room/id/{id}`: the set in
/// `room.set`). Modifier emotes, which change the emote before them, are
/// left out.
pub fn parse_ffz(json: &str) -> Vec<ThirdPartyEmote> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    let Some(sets) = root.get("sets").and_then(Value::as_object) else {
        return Vec::new();
    };
    let wanted: Vec<String> = if let Some(defaults) = root.get("default_sets") {
        defaults
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(|s| s.as_u64().map(|n| n.to_string()))
            .collect()
    } else if let Some(set) = root.get("room").and_then(|r| r.get("set")) {
        set.as_u64().map(|n| n.to_string()).into_iter().collect()
    } else {
        sets.keys().cloned().collect()
    };
    wanted
        .iter()
        .filter_map(|id| sets.get(id))
        .filter_map(|s| s.get("emoticons").and_then(Value::as_array))
        .flatten()
        .filter(|e| !e.get("modifier").and_then(Value::as_bool).unwrap_or(false))
        .filter_map(|e| {
            let id = match e.get("id")? {
                Value::Number(n) => n.to_string(),
                Value::String(s) => s.clone(),
                _ => return None,
            };
            let name = str_of(e, "name").filter(|n| usable_name(n))?;
            let animated_url = ffz_url(e.get("animated"));
            let url = animated_url.clone().or_else(|| ffz_url(e.get("urls")))?;
            Some(ThirdPartyEmote {
                provider: Provider::Ffz,
                id,
                name: name.to_owned(),
                url,
                animated: animated_url.is_some(),
                zero_width: false,
            })
        })
        .collect()
}

/// Twitch badge art from Helix `GET /chat/badges/global` or
/// `GET /chat/badges?broadcaster_id=` (`data[].set_id`,
/// `data[].versions[].{id, image_url_1x, title}`), keyed `set/version`.
pub fn parse_twitch_badges(json: &str) -> Vec<(String, BadgeArt)> {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return Vec::new();
    };
    root.get("data")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .filter_map(|set| {
            let set_id = str_of(set, "set_id")?;
            let versions = set.get("versions")?.as_array()?;
            Some(versions.iter().filter_map(move |v| {
                let version = str_of(v, "id")?;
                let url = str_of(v, "image_url_1x")?;
                Some((
                    format!("{set_id}/{version}"),
                    BadgeArt {
                        url: url.to_owned(),
                        title: str_of(v, "title").unwrap_or(set_id).to_owned(),
                    },
                ))
            }))
        })
        .flatten()
        .collect()
}

/// Twitch emotes from Helix (`/chat/emotes/user`, `/chat/emotes/global`),
/// each with its still 1x image, and the next page's cursor if any.
pub fn parse_twitch_emotes(json: &str) -> (Vec<ThirdPartyEmote>, Option<String>) {
    let Ok(root) = serde_json::from_str::<Value>(json) else {
        return (Vec::new(), None);
    };
    let emotes = root
        .get("data")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .filter_map(|e| {
            let id = str_of(e, "id")?;
            let name = str_of(e, "name").filter(|n| usable_name(n))?;
            let animated = e
                .get("format")
                .and_then(Value::as_array)
                .is_some_and(|f| f.iter().any(|v| v.as_str() == Some("animated")));
            Some(ThirdPartyEmote {
                provider: Provider::Twitch,
                id: id.to_owned(),
                name: name.to_owned(),
                url: format!("https://static-cdn.jtvnw.net/emoticons/v2/{id}/static/dark/1.0"),
                animated,
                zero_width: false,
            })
        })
        .collect();
    let cursor = root
        .get("pagination")
        .and_then(|p| str_of(p, "cursor"))
        .map(str::to_owned);
    (emotes, cursor)
}

/// Emotes and badges for the channel being read.
#[derive(Clone, Debug, Default)]
pub struct Catalog {
    /// Name -> (rank, emote); a lower rank wins.
    emotes: HashMap<String, (u8, ThirdPartyEmote)>,
    global_badges: HashMap<String, BadgeArt>,
    channel_badges: HashMap<String, BadgeArt>,
    /// The signed-in user's Twitch emotes, for the picker only.
    twitch_emotes: Vec<ThirdPartyEmote>,
    /// 7TV paints and badges, and who wears them.
    pub cosmetics: crate::seventv::Cosmetics,
}

fn rank(provider: Provider, scope: Scope) -> u8 {
    let p = match provider {
        Provider::SevenTv => 0,
        Provider::Bttv => 1,
        Provider::Ffz => 2,
        /* Never in `emotes`; listed apart in the picker. */
        Provider::Twitch | Provider::Kick => 0,
    };
    match scope {
        Scope::Channel => p,
        Scope::Global => 3 + p,
    }
}

impl Catalog {
    /// Adds emotes; a name already held by a higher-ranked emote keeps it.
    /// Returns how many emotes were offered.
    pub fn add_emotes(&mut self, scope: Scope, emotes: Vec<ThirdPartyEmote>) -> usize {
        let count = emotes.len();
        for emote in emotes {
            let r = rank(emote.provider, scope);
            match self.emotes.get(&emote.name) {
                Some((held, _)) if *held <= r => {}
                _ => {
                    self.emotes.insert(emote.name.clone(), (r, emote));
                }
            }
        }
        count
    }

    /// Drops every emote of one provider and scope, so a reload replaces
    /// them.
    pub fn clear_emotes(&mut self, provider: Provider, scope: Scope) {
        let r = rank(provider, scope);
        self.emotes.retain(|_, (held, _)| *held != r);
    }

    pub fn emote(&self, name: &str) -> Option<&ThirdPartyEmote> {
        self.emotes.get(name).map(|(_, e)| e)
    }

    /// Replaces (or, for a later page, extends) the Twitch emotes the
    /// picker lists. They never change how messages are drawn.
    pub fn set_twitch_emotes(&mut self, emotes: Vec<ThirdPartyEmote>, append: bool) {
        if !append {
            self.twitch_emotes.clear();
        }
        self.twitch_emotes.extend(emotes);
    }

    /// The emote picker's list: Twitch emotes, then the channel's, then
    /// global ones, each by name; `filter` keeps names that contain it
    /// (any case). At most `limit`, so an old PC never draws thousands.
    pub fn picker(&self, filter: &str, limit: usize) -> Vec<&ThirdPartyEmote> {
        let filter = filter.trim().to_lowercase();
        let keep = |name: &str| filter.is_empty() || name.to_lowercase().contains(&filter);
        let mut seen = std::collections::HashSet::new();
        let mut twitch: Vec<&ThirdPartyEmote> = self
            .twitch_emotes
            .iter()
            .filter(|e| keep(&e.name) && seen.insert(e.name.as_str()))
            .collect();
        twitch.sort_by_cached_key(|e| e.name.to_lowercase());
        let mut others: Vec<(u8, &ThirdPartyEmote)> = self
            .emotes
            .values()
            .filter(|(_, e)| keep(&e.name) && !seen.contains(e.name.as_str()))
            .map(|(r, e)| (*r, e))
            .collect();
        others.sort_by_cached_key(|(r, e)| (*r, e.name.to_lowercase()));
        twitch
            .into_iter()
            .chain(others.into_iter().map(|(_, e)| e))
            .take(limit)
            .collect()
    }

    pub fn emote_count(&self) -> usize {
        self.emotes.len()
    }

    pub fn set_badges(&mut self, scope: Scope, badges: Vec<(String, BadgeArt)>) {
        let map = badges.into_iter().collect();
        match scope {
            Scope::Global => self.global_badges = map,
            Scope::Channel => self.channel_badges = map,
        }
    }

    /// A `set/version` badge's art: the channel's own (sub badges) first.
    pub fn badge(&self, key: &str) -> Option<&BadgeArt> {
        self.channel_badges
            .get(key)
            .or_else(|| self.global_badges.get(key))
    }

    /// Splits a message into text and emotes: Twitch's emotes by position,
    /// then catalog emotes by word in the remaining text.
    pub fn segments(&self, text: &str, twitch: &[Emote]) -> Vec<Segment> {
        let mut out = Vec::new();
        for segment in crate::segments(text, twitch) {
            match segment {
                Segment::Text(t) => self.split_words(&t, &mut out),
                other => out.push(other),
            }
        }
        out
    }

    fn split_words(&self, text: &str, out: &mut Vec<Segment>) {
        let mut pending = String::new();
        let mut word_start = None;
        let flush_word = |word: &str, pending: &mut String, out: &mut Vec<Segment>| {
            if let Some(e) = self.emote(word) {
                if !pending.is_empty() {
                    out.push(Segment::Text(std::mem::take(pending)));
                }
                out.push(Segment::ThirdParty(e.clone()));
            } else {
                pending.push_str(word);
            }
        };
        for (i, ch) in text.char_indices() {
            if ch.is_whitespace() {
                if let Some(start) = word_start.take() {
                    flush_word(&text[start..i], &mut pending, out);
                }
                pending.push(ch);
            } else if word_start.is_none() {
                word_start = Some(i);
            }
        }
        if let Some(start) = word_start {
            flush_word(&text[start..], &mut pending, out);
        }
        if !pending.is_empty() {
            out.push(Segment::Text(pending));
        }
    }
}

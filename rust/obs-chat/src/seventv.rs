//! 7TV cosmetics: name paints and badges, pushed by 7TV's EventAPI.
//!
//! The dock subscribes to `cosmetic.*` and `entitlement.*` for the channel
//! over Server-Sent Events. 7TV then sends badge and paint definitions, and
//! which chatter (matched by Twitch user id) wears which, for the chatters
//! whose own 7TV clients say they are in the channel. A definition can
//! arrive after the entitlement that uses it. DRO-BS only listens: it never
//! announces the user's own presence.

use std::collections::HashMap;

use serde_json::Value;

/// How a paint fills a name.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PaintKind {
    Linear,
    Radial,
    /// An image; drawn as its first stop or color here.
    Image,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Shadow {
    pub x: f32,
    pub y: f32,
    pub radius: f32,
    /// 0xRRGGBBAA.
    pub rgba: u32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Paint {
    pub id: String,
    pub name: String,
    pub kind: PaintKind,
    pub repeat: bool,
    /// Degrees, CSS-style (0 = to top, 90 = to right).
    pub angle: f32,
    /// (position 0..1, 0xRRGGBBAA), sorted by position.
    pub stops: Vec<(f32, u32)>,
    /// A solid color some paints carry instead of stops.
    pub color: Option<u32>,
    pub image_url: String,
    pub shadows: Vec<Shadow>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Badge {
    pub id: String,
    pub tooltip: String,
    /// The 1x image.
    pub url: String,
}

/// One EventAPI dispatch, as far as the chat dock cares.
#[derive(Clone, Debug, PartialEq)]
pub enum Dispatch {
    Paint(Paint),
    Badge(Badge),
    /// `twitch_id` wears cosmetic `ref_id` (a badge or a paint).
    Entitle {
        twitch_id: String,
        ref_id: String,
        badge: bool,
    },
    /// `twitch_id` no longer wears `ref_id`.
    Withdraw {
        twitch_id: String,
        ref_id: String,
        badge: bool,
    },
}

/// The SSE URL that streams one channel's cosmetics and entitlements.
pub fn subscribe_url(room_id: &str) -> Option<String> {
    if room_id.is_empty() || !room_id.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    let cond = format!("<ctx=channel;platform=TWITCH;id={room_id}>");
    Some(format!(
        "https://events.7tv.io/v3@cosmetic.*{cond},entitlement.*{cond}"
    ))
}

/// 7TV packs colors as a signed 32-bit 0xRRGGBBAA.
fn color(v: &Value) -> Option<u32> {
    v.as_i64().and_then(|n| {
        u32::try_from(n)
            .ok()
            .or_else(|| i32::try_from(n).ok().map(|n| n as u32))
    })
}

fn text(v: &Value, key: &str) -> String {
    v.get(key).and_then(Value::as_str).unwrap_or("").to_owned()
}

fn https(url: &str) -> String {
    match url.strip_prefix("//") {
        Some(rest) => format!("https://{rest}"),
        None => url.to_owned(),
    }
}

fn parse_paint(id: &str, data: &Value) -> Option<Paint> {
    let kind = match data.get("function").and_then(Value::as_str)? {
        "LINEAR_GRADIENT" => PaintKind::Linear,
        "RADIAL_GRADIENT" => PaintKind::Radial,
        "URL" => PaintKind::Image,
        _ => return None,
    };
    let mut stops: Vec<(f32, u32)> = data
        .get("stops")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .filter_map(|s| {
            let at = s.get("at").and_then(Value::as_f64)?;
            Some((at.clamp(0.0, 1.0) as f32, color(s.get("color")?)?))
        })
        .take(32)
        .collect();
    stops.sort_by(|a, b| a.0.total_cmp(&b.0));
    let shadows = data
        .get("shadows")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .filter_map(|s| {
            let num = |k| {
                s.get(k)
                    .and_then(Value::as_f64)
                    .map(|n| n.clamp(-20.0, 20.0) as f32)
            };
            Some(Shadow {
                x: num("x_offset").unwrap_or(0.0),
                y: num("y_offset").unwrap_or(0.0),
                radius: num("radius").unwrap_or(0.0).abs(),
                rgba: color(s.get("color")?)?,
            })
        })
        .take(4)
        .collect();
    Some(Paint {
        id: id.to_owned(),
        name: text(data, "name"),
        kind,
        repeat: data.get("repeat").and_then(Value::as_bool).unwrap_or(false),
        angle: data.get("angle").and_then(Value::as_f64).unwrap_or(90.0) as f32,
        stops,
        color: data.get("color").and_then(color),
        image_url: https(&text(data, "image_url")),
        shadows,
    })
}

fn parse_badge(id: &str, data: &Value) -> Option<Badge> {
    let host = data
        .get("host")
        .and_then(|h| h.get("url"))
        .and_then(Value::as_str)?;
    Some(Badge {
        id: id.to_owned(),
        tooltip: text(data, "tooltip"),
        url: format!("{}/1x.webp", https(host)),
    })
}

fn twitch_id(user: &Value) -> Option<String> {
    user.get("connections")
        .and_then(Value::as_array)?
        .iter()
        .find(|c| c.get("platform").and_then(Value::as_str) == Some("TWITCH"))
        .and_then(|c| c.get("id").and_then(Value::as_str))
        .map(str::to_owned)
}

/// Reads one SSE `data:` payload: `{"type": "...", "body": {"object": ...}}`.
/// None for heartbeats, acks and anything the dock does not use.
pub fn parse_dispatch(json: &str) -> Option<Dispatch> {
    let v: Value = serde_json::from_str(json).ok()?;
    // SSE sends the dispatch itself; the WebSocket wraps it in `d`.
    let v = v.get("d").filter(|d| d.get("type").is_some()).unwrap_or(&v);
    let kind = v.get("type")?.as_str()?;
    let object = v.get("body")?.get("object")?;
    let id = object.get("id")?.as_str()?;
    let object_kind = object.get("kind").and_then(Value::as_str).unwrap_or("");
    match kind {
        "cosmetic.create" | "cosmetic.update" => {
            let data = object.get("data")?;
            match object_kind {
                "PAINT" => parse_paint(id, data).map(Dispatch::Paint),
                "BADGE" => parse_badge(id, data).map(Dispatch::Badge),
                _ => None,
            }
        }
        "entitlement.create" | "entitlement.delete" => {
            let badge = match object_kind {
                "BADGE" => true,
                "PAINT" => false,
                _ => return None,
            };
            let twitch_id = twitch_id(object.get("user")?)?;
            let ref_id = object.get("ref_id")?.as_str()?.to_owned();
            Some(if kind == "entitlement.create" {
                Dispatch::Entitle {
                    twitch_id,
                    ref_id,
                    badge,
                }
            } else {
                Dispatch::Withdraw {
                    twitch_id,
                    ref_id,
                    badge,
                }
            })
        }
        _ => None,
    }
}

/// Paints, badges and who wears them, for the channel being read.
#[derive(Clone, Debug, Default)]
pub struct Cosmetics {
    paints: HashMap<String, Paint>,
    badges: HashMap<String, Badge>,
    user_paint: HashMap<String, String>,
    user_badge: HashMap<String, String>,
}

/// More than any chat shows; keeps a long stream from growing without end.
const MAX_USERS: usize = 20_000;

impl Cosmetics {
    /// Applies a dispatch; true when what some chatter shows changed.
    pub fn apply(&mut self, d: Dispatch) -> bool {
        match d {
            Dispatch::Paint(p) => {
                let used = self.user_paint.values().any(|id| *id == p.id);
                self.paints.insert(p.id.clone(), p);
                used
            }
            Dispatch::Badge(b) => {
                let used = self.user_badge.values().any(|id| *id == b.id);
                self.badges.insert(b.id.clone(), b);
                used
            }
            Dispatch::Entitle {
                twitch_id,
                ref_id,
                badge,
            } => {
                let map = if badge {
                    &mut self.user_badge
                } else {
                    &mut self.user_paint
                };
                if map.len() >= MAX_USERS && !map.contains_key(&twitch_id) {
                    return false;
                }
                let changed = map.get(&twitch_id) != Some(&ref_id);
                map.insert(twitch_id, ref_id);
                changed
            }
            Dispatch::Withdraw {
                twitch_id,
                ref_id,
                badge,
            } => {
                let map = if badge {
                    &mut self.user_badge
                } else {
                    &mut self.user_paint
                };
                if map.get(&twitch_id) == Some(&ref_id) {
                    map.remove(&twitch_id);
                    true
                } else {
                    false
                }
            }
        }
    }

    pub fn paint_for(&self, twitch_id: &str) -> Option<&Paint> {
        self.user_paint
            .get(twitch_id)
            .and_then(|id| self.paints.get(id))
    }

    pub fn badge_for(&self, twitch_id: &str) -> Option<&Badge> {
        self.user_badge
            .get(twitch_id)
            .and_then(|id| self.badges.get(id))
    }

    /// Forgets who wears what (a new channel); definitions stay.
    pub fn clear_users(&mut self) {
        self.user_paint.clear();
        self.user_badge.clear();
    }
}

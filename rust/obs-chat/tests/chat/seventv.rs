//! 7TV cosmetics (name paints and badges) from EventAPI dispatches.

use obs_chat::seventv::{
    Badge, Cosmetics, Dispatch, PaintKind, Shadow, parse_dispatch, subscribe_url,
};

const PAINT: &str = r#"{"type":"cosmetic.create","body":{"id":"x","kind":"COSMETIC","object":{
  "id":"01PAINT","kind":"PAINT","data":{"id":"01PAINT","name":"Sunset","color":null,
  "function":"LINEAR_GRADIENT","repeat":false,"angle":45,"image_url":"",
  "stops":[{"at":1,"color":-16776961},{"at":0,"color":-65281}],
  "shadows":[{"x_offset":0,"y_offset":0,"radius":4,"color":255}]}}}}"#;

const BADGE: &str = r#"{"type":"cosmetic.create","body":{"id":"x","object":{
  "id":"01BADGE","kind":"BADGE","data":{"id":"01BADGE","name":"Subscriber",
  "tooltip":"7TV Subscriber","host":{"url":"//cdn.7tv.app/badge/01BADGE","files":[]}}}}}"#;

fn entitle(kind: &str, ref_id: &str, twitch: &str, create: bool) -> String {
    let event = if create {
        "entitlement.create"
    } else {
        "entitlement.delete"
    };
    format!(
        r#"{{"type":"{event}","body":{{"id":"e","object":{{"id":"ent","kind":"{kind}","ref_id":"{ref_id}",
        "user":{{"id":"7tvuser","connections":[{{"platform":"KICK","id":"999"}},
        {{"platform":"TWITCH","id":"{twitch}"}}]}}}}}}}}"#
    )
}

#[test]
fn subscribe_url_for_a_channel() {
    assert_eq!(
        subscribe_url("123456").as_deref(),
        Some(
            "https://events.7tv.io/v3@cosmetic.*<ctx=channel;platform=TWITCH;id=123456>,\
             entitlement.*<ctx=channel;platform=TWITCH;id=123456>"
        )
    );
    assert_eq!(subscribe_url(""), None);
    assert_eq!(subscribe_url("12;x"), None);
}

#[test]
fn paint_definition() {
    let Some(Dispatch::Paint(p)) = parse_dispatch(PAINT) else {
        panic!("not a paint");
    };
    assert_eq!(p.id, "01PAINT");
    assert_eq!(p.kind, PaintKind::Linear);
    assert!((p.angle - 45.0).abs() < f32::EPSILON);
    // Sorted by position; -65281 is 0xFFFF00FF (yellow), -16776961 0xFF0000FF (red).
    assert_eq!(p.stops, [(0.0, 0xFFFF_00FF), (1.0, 0xFF00_00FF)]);
    assert_eq!(
        p.shadows,
        [Shadow {
            x: 0.0,
            y: 0.0,
            radius: 4.0,
            rgba: 255
        }]
    );
}

#[test]
fn badge_definition() {
    assert_eq!(
        parse_dispatch(BADGE),
        Some(Dispatch::Badge(Badge {
            id: "01BADGE".into(),
            tooltip: "7TV Subscriber".into(),
            url: "https://cdn.7tv.app/badge/01BADGE/1x.webp".into(),
        }))
    );
}

#[test]
fn entitlements_match_by_twitch_connection() {
    assert_eq!(
        parse_dispatch(&entitle("PAINT", "01PAINT", "141981764", true)),
        Some(Dispatch::Entitle {
            twitch_id: "141981764".into(),
            ref_id: "01PAINT".into(),
            badge: false,
        })
    );
    assert_eq!(parse_dispatch(&entitle("EMOTE_SET", "s", "1", true)), None);
    for junk in [
        "",
        "{}",
        r#"{"type":"heartbeat"}"#,
        r#"{"type":"cosmetic.create","body":{}}"#,
    ] {
        assert_eq!(parse_dispatch(junk), None, "{junk}");
    }
}

#[test]
fn definition_may_come_after_the_entitlement() {
    let mut c = Cosmetics::default();
    assert!(c.apply(parse_dispatch(&entitle("PAINT", "01PAINT", "42", true)).unwrap()));
    assert!(c.paint_for("42").is_none(), "no definition yet");
    assert!(
        c.apply(parse_dispatch(PAINT).unwrap()),
        "a definition someone wears redraws"
    );
    assert_eq!(c.paint_for("42").map(|p| p.name.as_str()), Some("Sunset"));
    assert!(
        !c.apply(parse_dispatch(&entitle("PAINT", "01PAINT", "42", true)).unwrap()),
        "the same entitlement again changes nothing"
    );

    c.apply(parse_dispatch(BADGE).unwrap());
    c.apply(parse_dispatch(&entitle("BADGE", "01BADGE", "42", true)).unwrap());
    assert_eq!(
        c.badge_for("42").map(|b| b.tooltip.as_str()),
        Some("7TV Subscriber")
    );

    assert!(!c.apply(parse_dispatch(&entitle("PAINT", "other", "42", false)).unwrap()));
    assert!(c.apply(parse_dispatch(&entitle("PAINT", "01PAINT", "42", false)).unwrap()));
    assert!(c.paint_for("42").is_none());

    c.clear_users();
    assert!(c.badge_for("42").is_none());
}

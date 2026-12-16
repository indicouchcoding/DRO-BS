//! Third-party emotes (7TV, BetterTTV, FrankerFaceZ) and Twitch badge art,
//! from the shapes each service's API returns.

use obs_chat::emotes::{
    BadgeArt, Catalog, Provider, Scope, parse_bttv, parse_ffz, parse_seventv, parse_twitch_badges,
    parse_twitch_emotes,
};
use obs_chat::{Emote, Segment, parse_twitch};

const SEVENTV_GLOBAL: &str = r#"{
  "id": "01HKQT8EWR000ESSWF3625XCS4", "name": "Global Emotes",
  "emotes": [
    {"id": "60ae7316f7c927fad14e6ca2", "name": "Clap", "flags": 0,
     "data": {"animated": true, "host": {"url": "//cdn.7tv.app/emote/60ae7316f7c927fad14e6ca2",
       "files": [{"name": "1x.webp", "width": 32, "height": 32, "format": "WEBP"}]}}},
    {"id": "6268904f4f54759b7184fa72", "name": "RainTime", "flags": 256,
     "data": {"animated": true, "host": {"url": "//cdn.7tv.app/emote/6268904f4f54759b7184fa72", "files": []}}},
    {"id": "bad", "name": "has space", "flags": 0, "data": {}},
    {"name": "NoId"}
  ]
}"#;

const SEVENTV_USER: &str = r#"{
  "id": "1", "platform": "TWITCH", "username": "indicouch",
  "emote_set": {"id": "set", "emotes": [
    {"id": "63a1a4f0", "name": "KEKW", "flags": 0,
     "data": {"animated": false, "host": {"url": "//cdn.7tv.app/emote/63a1a4f0", "files": []}}}
  ]}
}"#;

const BTTV_GLOBAL: &str = r#"[
  {"id": "54fa925e01e468494b85b54d", "code": "OhMyGoodness", "imageType": "png", "animated": false, "userId": "x"},
  {"id": "566c9fc265dbbdab32ec053b", "code": "FeelsBirthdayMan", "imageType": "gif", "userId": "x"}
]"#;

const BTTV_CHANNEL: &str = r#"{
  "id": "u", "bots": [], "avatar": "",
  "channelEmotes": [{"id": "5e76d338d6581c3724c0f0b2", "code": "KEKW", "imageType": "png", "animated": false}],
  "sharedEmotes": [{"id": "5ada077451d4120ea3918426", "code": "blobDance", "imageType": "gif", "animated": true}]
}"#;

const FFZ_GLOBAL: &str = r#"{
  "default_sets": [3],
  "sets": {
    "3": {"id": 3, "title": "Global Emotes", "emoticons": [
      {"id": 25927, "name": "CatBag", "modifier": false,
       "urls": {"1": "https://cdn.frankerfacez.com/emote/25927/1", "2": "https://cdn.frankerfacez.com/emote/25927/2"}},
      {"id": 720507, "name": "ffzHyper", "modifier": true, "urls": {"1": "https://cdn.frankerfacez.com/emote/720507/1"}}
    ]},
    "4330": {"id": 4330, "emoticons": [
      {"id": 1, "name": "NotDefault", "urls": {"1": "https://cdn.frankerfacez.com/emote/1/1"}}
    ]}
  },
  "users": {}
}"#;

const FFZ_ROOM: &str = r#"{
  "room": {"_id": 1, "id": "indicouch", "twitch_id": 123, "set": 77},
  "sets": {"77": {"id": 77, "emoticons": [
    {"id": 381875, "name": "KEKW", "urls": {"1": "https://cdn.frankerfacez.com/emote/381875/1"}},
    {"id": 9, "name": "Dance", "urls": {"1": "https://cdn.frankerfacez.com/emote/9/1"},
     "animated": {"1": "https://cdn.frankerfacez.com/emote/9/animated/1"}}
  ]}}
}"#;

const TWITCH_BADGES: &str = r#"{"data": [
  {"set_id": "moderator", "versions": [
    {"id": "1", "image_url_1x": "https://static-cdn.jtvnw.net/badges/v1/3267646d/1", "title": "Moderator"}]},
  {"set_id": "subscriber", "versions": [
    {"id": "0", "image_url_1x": "https://static-cdn.jtvnw.net/badges/v1/5d9f2208/1", "title": "Subscriber"},
    {"id": "12", "image_url_1x": "https://static-cdn.jtvnw.net/badges/v1/global12/1", "title": "1-Year Subscriber"}]}
]}"#;

const CHANNEL_BADGES: &str = r#"{"data": [
  {"set_id": "subscriber", "versions": [
    {"id": "12", "image_url_1x": "https://static-cdn.jtvnw.net/badges/v1/channel12/1", "title": "1-Year Subscriber"}]}
]}"#;

#[test]
fn seventv_global_set_and_user_set() {
    let global = parse_seventv(SEVENTV_GLOBAL);
    assert_eq!(
        global.len(),
        2,
        "a name with a space or a missing id is skipped"
    );
    assert_eq!(global[0].name, "Clap");
    assert_eq!(global[0].provider, Provider::SevenTv);
    assert_eq!(
        global[0].url,
        "https://cdn.7tv.app/emote/60ae7316f7c927fad14e6ca2/1x.webp"
    );
    assert!(global[0].animated);
    assert!(!global[0].zero_width);
    assert!(global[1].zero_width, "flag 1 << 8 is zero-width");

    let user = parse_seventv(SEVENTV_USER);
    assert_eq!(user.len(), 1);
    assert_eq!(user[0].name, "KEKW");
    assert!(!user[0].animated);
}

#[test]
fn bttv_global_list_and_channel_object() {
    let global = parse_bttv(BTTV_GLOBAL);
    assert_eq!(global.len(), 2);
    assert_eq!(
        global[0].url,
        "https://cdn.betterttv.net/emote/54fa925e01e468494b85b54d/1x.webp"
    );
    assert!(!global[0].animated);
    assert!(global[1].animated, "a gif is animated without the flag");

    let channel = parse_bttv(BTTV_CHANNEL);
    let names: Vec<&str> = channel.iter().map(|e| e.name.as_str()).collect();
    assert_eq!(names, ["KEKW", "blobDance"], "channel and shared emotes");
}

#[test]
fn ffz_default_sets_and_room_set() {
    let global = parse_ffz(FFZ_GLOBAL);
    let names: Vec<&str> = global.iter().map(|e| e.name.as_str()).collect();
    assert_eq!(
        names,
        ["CatBag"],
        "only default sets; modifier emotes are left out"
    );
    assert_eq!(global[0].id, "25927");
    assert_eq!(global[0].url, "https://cdn.frankerfacez.com/emote/25927/1");

    let room = parse_ffz(FFZ_ROOM);
    assert_eq!(room.len(), 2);
    assert_eq!(
        room[1].url,
        "https://cdn.frankerfacez.com/emote/9/animated/1"
    );
    assert!(room[1].animated);
}

#[test]
fn junk_json_gives_no_emotes() {
    for junk in [
        "",
        "null",
        "{",
        "[1,2]",
        r#"{"emotes": 5}"#,
        r#"{"sets": []}"#,
    ] {
        assert!(parse_seventv(junk).is_empty(), "{junk}");
        assert!(parse_bttv(junk).is_empty(), "{junk}");
        assert!(parse_ffz(junk).is_empty(), "{junk}");
        assert!(parse_twitch_badges(junk).is_empty(), "{junk}");
    }
}

#[test]
fn channel_beats_global_and_7tv_beats_bttv_beats_ffz() {
    let mut cat = Catalog::default();
    cat.add_emotes(Scope::Global, parse_ffz(FFZ_ROOM));
    cat.add_emotes(Scope::Channel, parse_ffz(FFZ_ROOM));
    assert_eq!(cat.emote("KEKW").map(|e| e.provider), Some(Provider::Ffz));
    cat.add_emotes(Scope::Channel, parse_bttv(BTTV_CHANNEL));
    assert_eq!(cat.emote("KEKW").map(|e| e.provider), Some(Provider::Bttv));
    cat.add_emotes(Scope::Global, parse_seventv(SEVENTV_USER));
    assert_eq!(
        cat.emote("KEKW").map(|e| e.provider),
        Some(Provider::Bttv),
        "a global 7TV emote does not take a channel BTTV name"
    );
    cat.add_emotes(Scope::Channel, parse_seventv(SEVENTV_USER));
    assert_eq!(
        cat.emote("KEKW").map(|e| e.provider),
        Some(Provider::SevenTv)
    );

    cat.clear_emotes(Provider::SevenTv, Scope::Channel);
    assert_eq!(cat.emote("KEKW"), None, "a cleared name waits for a reload");
    assert!(cat.emote("blobDance").is_some());
}

#[test]
fn words_become_emotes_and_twitch_emotes_stay() {
    let mut cat = Catalog::default();
    cat.add_emotes(Scope::Global, parse_seventv(SEVENTV_GLOBAL));
    cat.add_emotes(Scope::Channel, parse_bttv(BTTV_CHANNEL));

    // "Kappa" is a Twitch emote (position 0-4); "KEKW" and "Clap" are not.
    let twitch = [Emote {
        id: "25".into(),
        start: 0,
        end: 4,
    }];
    let segs = cat.segments("Kappa KEKW that Clap  Clapping KEKW", &twitch);
    let shape: Vec<String> = segs
        .iter()
        .map(|s| match s {
            Segment::Text(t) => format!("T({t})"),
            Segment::Emote { name, .. } => format!("E({name})"),
            Segment::ThirdParty(e) => format!("3({})", e.name),
        })
        .collect();
    assert_eq!(
        shape,
        [
            "E(Kappa)",
            "T( )",
            "3(KEKW)",
            "T( that )",
            "3(Clap)",
            "T(  Clapping )",
            "3(KEKW)",
        ]
    );
}

#[test]
fn emote_names_match_whole_words_only() {
    let mut cat = Catalog::default();
    cat.add_emotes(Scope::Channel, parse_bttv(BTTV_CHANNEL));
    let segs = cat.segments("KEKW, kekw xKEKW KEKW", &[]);
    assert_eq!(
        segs,
        [
            Segment::Text("KEKW, kekw xKEKW ".into()),
            Segment::ThirdParty(cat.emote("KEKW").cloned().unwrap()),
        ],
        "case and punctuation must match exactly"
    );
    assert_eq!(cat.segments("", &[]), []);
    assert_eq!(
        cat.segments("no emotes here", &[]),
        [Segment::Text("no emotes here".into())]
    );
}

#[test]
fn channel_badges_override_global_ones() {
    let mut cat = Catalog::default();
    cat.set_badges(Scope::Global, parse_twitch_badges(TWITCH_BADGES));
    assert_eq!(
        cat.badge("moderator/1"),
        Some(&BadgeArt {
            url: "https://static-cdn.jtvnw.net/badges/v1/3267646d/1".into(),
            title: "Moderator".into(),
        })
    );
    assert_eq!(
        cat.badge("subscriber/12").map(|b| b.url.as_str()),
        Some("https://static-cdn.jtvnw.net/badges/v1/global12/1")
    );
    cat.set_badges(Scope::Channel, parse_twitch_badges(CHANNEL_BADGES));
    assert_eq!(
        cat.badge("subscriber/12").map(|b| b.url.as_str()),
        Some("https://static-cdn.jtvnw.net/badges/v1/channel12/1")
    );
    assert_eq!(cat.badge("vip/1"), None);
}

#[test]
fn messages_carry_badge_versions_room_and_user() {
    let e = parse_twitch(
        "@badge-info=subscriber/14;badges=moderator/1,subscriber/12;color=#FF0000;display-name=Indi;\
         emotes=;id=abc;room-id=123456;user-id=789 :indi!indi@indi.tmi.twitch.tv PRIVMSG #indicouch :hi",
    );
    assert_eq!(e.badges, ["moderator", "subscriber"]);
    assert_eq!(e.badge_versions, ["moderator/1", "subscriber/12"]);
    assert_eq!(e.room_id, "123456");
    assert_eq!(e.user_id, "789");

    let room = parse_twitch(
        "@emote-only=0;followers-only=-1;r9k=0;room-id=123456;slow=0;subs-only=0 :tmi.twitch.tv ROOMSTATE #indicouch",
    );
    assert_eq!(room.kind, obs_chat::EventKind::RoomState);
    assert_eq!(room.room_id, "123456");
}

const TWITCH_USER_EMOTES: &str = r#"{
  "data": [
    {"id": "25", "name": "Kappa", "emote_type": "globals", "format": ["static"]},
    {"id": "emotesv2_abc", "name": "indiHype", "emote_type": "subscriptions", "format": ["static", "animated"]},
    {"id": "", "name": "NoId"},
    {"id": "9", "name": "two words"}
  ],
  "template": "https://static-cdn.jtvnw.net/emoticons/v2/{{id}}/{{format}}/{{theme_mode}}/{{scale}}",
  "pagination": {"cursor": "next-page"}
}"#;

#[test]
fn twitch_emotes_parse_with_a_static_1x_url_and_a_cursor() {
    let (emotes, cursor) = parse_twitch_emotes(TWITCH_USER_EMOTES);
    assert_eq!(cursor.as_deref(), Some("next-page"));
    let names: Vec<_> = emotes.iter().map(|e| e.name.as_str()).collect();
    assert_eq!(names, ["Kappa", "indiHype"]);
    assert_eq!(emotes[1].provider, Provider::Twitch);
    assert!(emotes[1].animated);
    /* The picker shows the still frame: lighter on an old PC. */
    assert_eq!(
        emotes[1].url,
        "https://static-cdn.jtvnw.net/emoticons/v2/emotesv2_abc/static/dark/1.0"
    );
    assert_eq!(parse_twitch_emotes(r#"{"data": []}"#).1, None);
    assert!(parse_twitch_emotes("not json").0.is_empty());
}

#[test]
fn twitch_emotes_never_turn_chat_words_into_emotes() {
    /* Twitch marks its own emotes in each message; a name in the picker
     * must not make the word an emote for everyone. */
    let mut catalog = Catalog::default();
    catalog.set_twitch_emotes(parse_twitch_emotes(TWITCH_USER_EMOTES).0, false);
    assert!(catalog.emote("Kappa").is_none());
    assert_eq!(catalog.emote_count(), 0);
}

#[test]
fn picker_lists_twitch_then_channel_then_global_and_filters() {
    let mut catalog = Catalog::default();
    catalog.add_emotes(Scope::Global, parse_seventv(SEVENTV_GLOBAL));
    catalog.add_emotes(Scope::Global, parse_bttv(BTTV_GLOBAL));
    catalog.add_emotes(Scope::Channel, parse_bttv(BTTV_CHANNEL));
    let (twitch, _) = parse_twitch_emotes(TWITCH_USER_EMOTES);
    catalog.set_twitch_emotes(twitch[..1].to_vec(), false);
    catalog.set_twitch_emotes(twitch[1..].to_vec(), true);

    let names: Vec<_> = catalog
        .picker("", 100)
        .iter()
        .map(|e| e.name.clone())
        .collect();
    assert_eq!(
        names,
        [
            "indiHype",
            "Kappa",
            "blobDance",
            "KEKW",
            "Clap",
            "RainTime",
            "FeelsBirthdayMan",
            "OhMyGoodness"
        ]
    );
    let found: Vec<_> = catalog
        .picker("ke", 100)
        .iter()
        .map(|e| e.name.clone())
        .collect();
    assert_eq!(found, ["KEKW"]);
    assert_eq!(catalog.picker("", 3).len(), 3);

    /* A reload replaces the Twitch list. */
    catalog.set_twitch_emotes(Vec::new(), false);
    assert_eq!(catalog.picker("", 100)[0].name, "blobDance");
}

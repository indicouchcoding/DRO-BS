//! The C ABI the frontend calls (frontend/utility/obs-chat.h).

use std::ffi::{CStr, CString, c_char};

use obs_chat::ffi::{
    OBS_CHAT_EVENT_MESSAGE, OBS_CHAT_EVENT_RAID, OBS_CHAT_FIELD_COLOR, OBS_CHAT_FIELD_DISPLAY,
    OBS_CHAT_FIELD_TEXT, OBS_CHAT_NUMBER_BITS, OBS_CHAT_NUMBER_COUNT, OBS_CHAT_SEGMENT_EMOTE,
    OBS_CHAT_SEGMENT_TEXT, obs_chat_anonymous_login, obs_chat_event_free, obs_chat_event_kind,
    obs_chat_event_number, obs_chat_event_segment, obs_chat_event_segment_count,
    obs_chat_event_string, obs_chat_normalize_channel, obs_chat_parse_twitch, obs_chat_string_free,
};

fn s(p: *const c_char) -> String {
    assert!(!p.is_null());
    // SAFETY: the crate returns NUL-terminated strings that live as long as
    // the event or until freed.
    unsafe { CStr::from_ptr(p) }.to_str().unwrap().to_owned()
}

#[test]
fn parse_round_trip() {
    let line = CString::new(
        "@bits=50;color=#FF0000;display-name=Al;emotes=25:3-7 :al!al@al PRIVMSG #c :hi Kappa",
    )
    .unwrap();
    // SAFETY: a live C string; the event is freed once.
    unsafe {
        let e = obs_chat_parse_twitch(line.as_ptr());
        assert_eq!(obs_chat_event_kind(e), OBS_CHAT_EVENT_MESSAGE);
        assert_eq!(s(obs_chat_event_string(e, OBS_CHAT_FIELD_DISPLAY)), "Al");
        assert_eq!(s(obs_chat_event_string(e, OBS_CHAT_FIELD_COLOR)), "#FF0000");
        assert_eq!(s(obs_chat_event_string(e, OBS_CHAT_FIELD_TEXT)), "hi Kappa");
        assert_eq!(s(obs_chat_event_string(e, 999)), "");
        assert_eq!(obs_chat_event_number(e, OBS_CHAT_NUMBER_BITS), 50);
        assert_eq!(obs_chat_event_number(e, 999), 0);
        assert_eq!(obs_chat_event_segment_count(e), 2);
        let mut kind = -1;
        let t = obs_chat_event_segment(e, 0, &mut kind);
        assert_eq!((kind, s(t)), (OBS_CHAT_SEGMENT_TEXT, "hi ".to_owned()));
        let t = obs_chat_event_segment(e, 1, &mut kind);
        assert_eq!((kind, s(t)), (OBS_CHAT_SEGMENT_EMOTE, "25".to_owned()));
        assert!(obs_chat_event_segment(e, 2, &mut kind).is_null());
        obs_chat_event_free(e);

        assert_eq!(obs_chat_event_kind(std::ptr::null()), 0);
        assert!(obs_chat_parse_twitch(std::ptr::null()).is_null());
        obs_chat_event_free(std::ptr::null_mut());
    }
}

#[test]
fn raid_round_trip() {
    let line = CString::new(
        "@display-name=R;login=r;msg-id=raid;msg-param-viewerCount=7 :tmi.twitch.tv USERNOTICE #c",
    )
    .unwrap();
    // SAFETY: as above.
    unsafe {
        let e = obs_chat_parse_twitch(line.as_ptr());
        assert_eq!(obs_chat_event_kind(e), OBS_CHAT_EVENT_RAID);
        assert_eq!(obs_chat_event_number(e, OBS_CHAT_NUMBER_COUNT), 7);
        obs_chat_event_free(e);
    }
}

#[test]
fn channel_and_login_round_trip() {
    let typed = CString::new("https://twitch.tv/IndiCouch").unwrap();
    let bad = CString::new("no way").unwrap();
    // SAFETY: live C strings; returned strings are freed once.
    unsafe {
        let c = obs_chat_normalize_channel(typed.as_ptr());
        assert_eq!(s(c), "indicouch");
        let login = obs_chat_anonymous_login(c, 7);
        assert!(s(login).ends_with("NICK justinfan7\r\nJOIN #indicouch\r\n"));
        obs_chat_string_free(login);
        obs_chat_string_free(c);
        assert!(obs_chat_normalize_channel(bad.as_ptr()).is_null());
        assert!(obs_chat_anonymous_login(bad.as_ptr(), 7).is_null());
        obs_chat_string_free(std::ptr::null_mut());
    }
}

#[test]
fn catalog_through_the_c_abi() {
    use obs_chat::ffi::{
        OBS_CHAT_EVENT_ROOM_STATE, OBS_CHAT_FIELD_BADGE_VERSIONS, OBS_CHAT_FIELD_ROOM_ID,
        OBS_CHAT_PROVIDER_7TV, OBS_CHAT_PROVIDER_BTTV, OBS_CHAT_SCOPE_CHANNEL,
        OBS_CHAT_SCOPE_GLOBAL, OBS_CHAT_SEGMENT_ANIMATED, OBS_CHAT_SEGMENT_THIRD_PARTY,
        obs_chat_catalog_badge, obs_chat_catalog_free, obs_chat_catalog_load,
        obs_chat_catalog_load_badges, obs_chat_catalog_new, obs_chat_event_kind,
        obs_chat_event_segment_flags, obs_chat_event_segment_name, obs_chat_parse_twitch_with,
    };

    let bttv = CString::new(
        r#"{"channelEmotes":[{"id":"e1","code":"KEKW","imageType":"gif","animated":true}],"sharedEmotes":[]}"#,
    )
    .unwrap();
    let badges = CString::new(
        r#"{"data":[{"set_id":"moderator","versions":[{"id":"1","image_url_1x":"https://b/mod","title":"Moderator"}]}]}"#,
    )
    .unwrap();
    let line = CString::new(
        "@badges=moderator/1;display-name=A;emotes=;id=1;room-id=42 :a!a@a PRIVMSG #c :hi KEKW",
    )
    .unwrap();
    // SAFETY: every pointer comes from this test and lives through the calls.
    unsafe {
        let cat = obs_chat_catalog_new();
        assert_eq!(
            obs_chat_catalog_load(
                cat,
                OBS_CHAT_PROVIDER_BTTV,
                OBS_CHAT_SCOPE_CHANNEL,
                bttv.as_ptr()
            ),
            1
        );
        assert_eq!(
            obs_chat_catalog_load(
                cat,
                OBS_CHAT_PROVIDER_7TV,
                OBS_CHAT_SCOPE_GLOBAL,
                c"{".as_ptr()
            ),
            0
        );
        assert_eq!(
            obs_chat_catalog_load(cat, 99, OBS_CHAT_SCOPE_GLOBAL, bttv.as_ptr()),
            0
        );
        assert_eq!(
            obs_chat_catalog_load_badges(cat, OBS_CHAT_SCOPE_GLOBAL, badges.as_ptr()),
            1
        );

        let mut title: *mut c_char = std::ptr::null_mut();
        let url = obs_chat_catalog_badge(cat, c"moderator/1".as_ptr(), &raw mut title);
        assert_eq!(CStr::from_ptr(url).to_str(), Ok("https://b/mod"));
        assert_eq!(CStr::from_ptr(title).to_str(), Ok("Moderator"));
        obs_chat_string_free(url);
        obs_chat_string_free(title);
        assert!(obs_chat_catalog_badge(cat, c"vip/1".as_ptr(), std::ptr::null_mut()).is_null());

        let e = obs_chat_parse_twitch_with(line.as_ptr(), cat);
        assert_eq!(obs_chat_event_segment_count(e), 2);
        let mut kind = -1;
        let value = obs_chat_event_segment(e, 1, &raw mut kind);
        assert_eq!(kind, OBS_CHAT_SEGMENT_THIRD_PARTY);
        assert_eq!(
            CStr::from_ptr(value).to_str(),
            Ok("https://cdn.betterttv.net/emote/e1/1x.webp")
        );
        assert_eq!(
            CStr::from_ptr(obs_chat_event_segment_name(e, 1)).to_str(),
            Ok("KEKW")
        );
        assert_eq!(
            obs_chat_event_segment_flags(e, 1),
            OBS_CHAT_SEGMENT_ANIMATED
        );
        assert!(obs_chat_event_segment_name(e, 9).is_null());
        assert_eq!(
            CStr::from_ptr(obs_chat_event_string(e, OBS_CHAT_FIELD_BADGE_VERSIONS)).to_str(),
            Ok("moderator/1")
        );
        assert_eq!(
            CStr::from_ptr(obs_chat_event_string(e, OBS_CHAT_FIELD_ROOM_ID)).to_str(),
            Ok("42")
        );
        obs_chat_event_free(e);

        let room = CString::new("@room-id=42 :tmi.twitch.tv ROOMSTATE #c").unwrap();
        let r = obs_chat_parse_twitch_with(room.as_ptr(), std::ptr::null());
        assert_eq!(obs_chat_event_kind(r), OBS_CHAT_EVENT_ROOM_STATE);
        obs_chat_event_free(r);
        obs_chat_catalog_free(cat);
    }
}

#[test]
fn sending_through_the_c_abi() {
    use obs_chat::ffi::{
        OBS_CHAT_SEND_DROPPED, OBS_CHAT_SEND_FAILED, OBS_CHAT_SEND_MISSING_SCOPE,
        OBS_CHAT_SEND_SENT, OBS_CHAT_SEND_UNAUTHORIZED, obs_chat_auth_has_scope,
        obs_chat_send_body, obs_chat_send_result,
    };
    let scope = CString::new("user:write:chat").unwrap();
    let validate = CString::new(r#"{"scopes":["chat:read","user:write:chat"]}"#).unwrap();
    // SAFETY: NUL-terminated strings; out pointers are valid or null.
    unsafe {
        assert!(obs_chat_auth_has_scope(validate.as_ptr(), scope.as_ptr()));
        assert!(!obs_chat_auth_has_scope(std::ptr::null(), scope.as_ptr()));

        let (room, me, hi) = (
            CString::new("111").unwrap(),
            CString::new("222").unwrap(),
            CString::new("hi").unwrap(),
        );
        let body = obs_chat_send_body(room.as_ptr(), me.as_ptr(), hi.as_ptr());
        assert_eq!(
            s(body),
            r#"{"broadcaster_id":"111","message":"hi","sender_id":"222"}"#
        );
        obs_chat_string_free(body);
        let empty = CString::new(" ").unwrap();
        assert!(obs_chat_send_body(room.as_ptr(), me.as_ptr(), empty.as_ptr()).is_null());

        let sent = CString::new(r#"{"data":[{"is_sent":true}]}"#).unwrap();
        let mut reason: *mut c_char = std::ptr::null_mut();
        assert_eq!(
            obs_chat_send_result(200, sent.as_ptr(), &mut reason),
            OBS_CHAT_SEND_SENT
        );
        assert!(reason.is_null());
        let dropped = CString::new(
            r#"{"data":[{"is_sent":false,"drop_reason":{"code":"x","message":"Slow mode."}}]}"#,
        )
        .unwrap();
        assert_eq!(
            obs_chat_send_result(200, dropped.as_ptr(), &mut reason),
            OBS_CHAT_SEND_DROPPED
        );
        assert_eq!(s(reason), "Slow mode.");
        obs_chat_string_free(reason);
        reason = std::ptr::null_mut();
        let expired = CString::new(r#"{"message":"Invalid OAuth token"}"#).unwrap();
        assert_eq!(
            obs_chat_send_result(401, expired.as_ptr(), &mut reason),
            OBS_CHAT_SEND_UNAUTHORIZED
        );
        let scope_missing =
            CString::new(r#"{"message":"Missing scope: user:write:chat"}"#).unwrap();
        assert_eq!(
            obs_chat_send_result(401, scope_missing.as_ptr(), std::ptr::null_mut()),
            OBS_CHAT_SEND_MISSING_SCOPE
        );
        assert_eq!(
            obs_chat_send_result(500, std::ptr::null(), &mut reason),
            OBS_CHAT_SEND_FAILED
        );
        assert!(reason.is_null());
    }
}

#[test]
fn picker_round_trip() {
    use obs_chat::ffi::{
        OBS_CHAT_PROVIDER_TWITCH, obs_chat_catalog_free, obs_chat_catalog_load_twitch_emotes,
        obs_chat_catalog_new, obs_chat_catalog_picker,
    };
    let json = CString::new(
        r#"{"data":[{"id":"25","name":"Kappa","format":["static"]}],"pagination":{"cursor":"c2"}}"#,
    )
    .unwrap();
    let filter = CString::new("kap").unwrap();
    // SAFETY: live C strings; the catalog and strings are freed once.
    unsafe {
        let cat = obs_chat_catalog_new();
        let mut cursor: *mut c_char = std::ptr::null_mut();
        assert_eq!(
            obs_chat_catalog_load_twitch_emotes(cat, json.as_ptr(), false, &mut cursor),
            1
        );
        assert_eq!(s(cursor), "c2");
        obs_chat_string_free(cursor);
        let list = obs_chat_catalog_picker(cat, filter.as_ptr(), 50);
        assert_eq!(
            s(list),
            format!(
                "{OBS_CHAT_PROVIDER_TWITCH}\tKappa\thttps://static-cdn.jtvnw.net/emoticons/v2/25/static/dark/1.0\n"
            )
        );
        obs_chat_string_free(list);
        obs_chat_catalog_free(cat);
    }
}

#[test]
fn stream_info_round_trip() {
    use obs_chat::ffi::{
        obs_chat_channel_info, obs_chat_channel_update_body, obs_chat_stream_live,
    };
    let channel =
        CString::new(r#"{"data":[{"title":"hi","game_name":"Art","game_id":"509660"}]}"#).unwrap();
    let stream =
        CString::new(r#"{"data":[{"viewer_count":5,"started_at":"1970-01-01T00:01:00Z"}]}"#)
            .unwrap();
    let title = CString::new("hello").unwrap();
    let game = CString::new("509660").unwrap();
    // SAFETY: live C strings and writable outputs; strings freed once.
    unsafe {
        let (mut t, mut c, mut id) = (
            std::ptr::null_mut(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        );
        assert!(obs_chat_channel_info(
            channel.as_ptr(),
            &mut t,
            &mut c,
            &mut id
        ));
        assert_eq!(
            (s(t), s(c), s(id)),
            ("hi".into(), "Art".into(), "509660".into())
        );
        for p in [t, c, id] {
            obs_chat_string_free(p);
        }
        let (mut viewers, mut started) = (0u64, 0i64);
        assert!(obs_chat_stream_live(
            stream.as_ptr(),
            &mut viewers,
            &mut started
        ));
        assert_eq!((viewers, started), (5, 60));
        let body = obs_chat_channel_update_body(title.as_ptr(), game.as_ptr());
        assert_eq!(s(body), r#"{"game_id":"509660","title":"hello"}"#);
        obs_chat_string_free(body);
    }
}

#[test]
fn follows_round_trip() {
    use obs_chat::ffi::obs_chat_new_follows;
    let first =
        CString::new(r#"{"data":[{"user_name":"Al","followed_at":"1970-01-01T00:01:00Z"}]}"#)
            .unwrap();
    let later = CString::new(
        r#"{"data":[{"user_name":"Bo","followed_at":"1970-01-01T00:02:00Z"},{"user_name":"Al","followed_at":"1970-01-01T00:01:00Z"}]}"#,
    )
    .unwrap();
    // SAFETY: live C strings, a writable i64; strings freed once.
    unsafe {
        let mut newest = -1i64;
        let recent = obs_chat_new_follows(first.as_ptr(), &mut newest);
        assert_eq!((s(recent), newest), ("60\tAl\n".to_owned(), 60));
        obs_chat_string_free(recent);
        let names = obs_chat_new_follows(later.as_ptr(), &mut newest);
        assert_eq!((s(names), newest), ("120\tBo\n".to_owned(), 120));
        obs_chat_string_free(names);
    }
}

#[test]
fn websocket_frames_through_c() {
    use obs_chat::ffi::{
        OBS_CHAT_WS_ERROR, OBS_CHAT_WS_NONE, obs_chat_ws_bytes_free, obs_chat_ws_frame,
        obs_chat_ws_handshake, obs_chat_ws_reader_free, obs_chat_ws_reader_new,
        obs_chat_ws_reader_next, obs_chat_ws_reader_push,
    };
    // SAFETY: live buffers and C strings; everything is freed once.
    unsafe {
        let mut len = 0usize;
        let frame = obs_chat_ws_frame(0xA, b"hi".as_ptr(), 2, 0x0102_0304, &mut len);
        assert_eq!(
            std::slice::from_raw_parts(frame, len),
            &[0x8A, 0x82, 1, 2, 3, 4, b'h' ^ 1, b'i' ^ 2]
        );
        obs_chat_ws_bytes_free(frame, len);

        let reader = obs_chat_ws_reader_new();
        let mut payload = std::ptr::null_mut();
        assert_eq!(
            obs_chat_ws_reader_next(reader, &mut payload, &mut len),
            OBS_CHAT_WS_NONE
        );
        obs_chat_ws_reader_push(reader, [0x81, 2, b'o', b'k'].as_ptr(), 4);
        assert_eq!(obs_chat_ws_reader_next(reader, &mut payload, &mut len), 1);
        assert_eq!(std::slice::from_raw_parts(payload, len), b"ok");
        obs_chat_ws_bytes_free(payload, len);
        obs_chat_ws_reader_push(reader, [0x81, 0x82].as_ptr(), 2);
        assert_eq!(
            obs_chat_ws_reader_next(reader, &mut payload, &mut len),
            OBS_CHAT_WS_ERROR
        );
        obs_chat_ws_reader_free(reader);

        let host = CString::new("eventsub.wss.twitch.tv").unwrap();
        let path = CString::new("/ws").unwrap();
        let key = CString::new("a2V5").unwrap();
        let request = obs_chat_ws_handshake(host.as_ptr(), path.as_ptr(), key.as_ptr());
        assert!(s(request).starts_with("GET /ws HTTP/1.1\r\n"));
        obs_chat_string_free(request);
    }
}

#[test]
fn eventsub_through_c() {
    use obs_chat::ffi::{
        OBS_CHAT_EVENTSUB_OTHER, OBS_CHAT_EVENTSUB_REDEMPTION, OBS_CHAT_EVENTSUB_WELCOME,
        obs_chat_eventsub_parse, obs_chat_eventsub_subscriptions,
    };
    let welcome = CString::new(
        r#"{"metadata":{"message_id":"w","message_type":"session_welcome"},"payload":{"session":{"id":"S","keepalive_timeout_seconds":10}}}"#,
    )
    .unwrap();
    let redeem = CString::new(
        r#"{"metadata":{"message_id":"r","message_type":"notification","subscription_type":"channel.channel_points_custom_reward_redemption.add"},"payload":{"event":{"user_name":"Viewer","user_input":"hi","reward":{"title":"Hydrate","cost":100}}}}"#,
    )
    .unwrap();
    // SAFETY: live C strings and out-pointers; every string is freed once.
    unsafe {
        let mut out: [*mut c_char; 4] = [std::ptr::null_mut(); 4];
        let mut n = 0i64;
        let parse = |json: &CString, out: &mut [*mut c_char; 4], n: &mut i64| {
            let [id, a, b, c] = out;
            obs_chat_eventsub_parse(json.as_ptr(), id, a, b, c, n)
        };
        assert_eq!(parse(&welcome, &mut out, &mut n), OBS_CHAT_EVENTSUB_WELCOME);
        assert_eq!(
            (s(out[0]), s(out[1]), n),
            ("w".to_owned(), "S".to_owned(), 10)
        );
        out.iter().for_each(|p| obs_chat_string_free(*p));
        assert_eq!(
            parse(&redeem, &mut out, &mut n),
            OBS_CHAT_EVENTSUB_REDEMPTION
        );
        let got: Vec<String> = out.iter().map(|p| s(*p)).collect();
        assert_eq!(got, ["r", "Viewer", "Hydrate", "hi"]);
        assert_eq!(n, 100);
        out.iter().for_each(|p| obs_chat_string_free(*p));
        let junk = CString::new("{").unwrap();
        assert_eq!(parse(&junk, &mut out, &mut n), OBS_CHAT_EVENTSUB_OTHER);
        out.iter().for_each(|p| obs_chat_string_free(*p));

        let id = CString::new("7").unwrap();
        let session = CString::new("S").unwrap();
        let list = obs_chat_eventsub_subscriptions(id.as_ptr(), id.as_ptr(), session.as_ptr());
        let text = s(list);
        obs_chat_string_free(list);
        let lines: Vec<&str> = text.lines().collect();
        assert_eq!(lines.len(), 8);
        assert!(lines[0].starts_with("channel.follow\t{"));
        assert!(lines[1].starts_with("channel.channel_points_custom_reward_redemption.add\t{"));
    }
}

#[test]
fn kick_through_c() {
    use obs_chat::ffi::{
        OBS_CHAT_EVENT_MESSAGE, OBS_CHAT_EVENT_NOTICE, OBS_CHAT_KICK_CHAT, OBS_CHAT_KICK_CHATROOM,
        OBS_CHAT_KICK_CONNECTED, OBS_CHAT_KICK_ERROR, OBS_CHAT_KICK_PING, OBS_CHAT_KICK_SLUG,
        OBS_CHAT_SEGMENT_THIRD_PARTY, obs_chat_event_segment, obs_chat_event_segment_count,
        obs_chat_kick_chatroom_id, obs_chat_kick_normalize, obs_chat_kick_parse,
        obs_chat_kick_pong, obs_chat_kick_subscribe, obs_chat_kick_url,
    };
    let up = CString::new(
        r#"{"event":"pusher:connection_established","data":"{\"socket_id\":\"1\",\"activity_timeout\":120}"}"#,
    )
    .unwrap();
    let ping = CString::new(r#"{"event":"pusher:ping","data":{}}"#).unwrap();
    let msg = CString::new(
        r##"{"event":"App\\Events\\ChatMessageEvent","data":"{\"id\":\"m\",\"content\":\"yo [emote:1:W]\",\"sender\":{\"username\":\"A\",\"slug\":\"a\",\"identity\":{\"color\":\"#fff\"}}}"}"##,
    )
    .unwrap();
    let error = CString::new(r#"{"event":"pusher:error","data":{"message":"nope"}}"#).unwrap();
    // SAFETY: live C strings and out-pointers; events and strings freed once.
    unsafe {
        let mut timeout = 0u64;
        let mut event = std::ptr::null_mut();
        assert_eq!(
            obs_chat_kick_parse(up.as_ptr(), &mut timeout, &mut event),
            OBS_CHAT_KICK_CONNECTED
        );
        assert_eq!(timeout, 120);
        assert!(event.is_null());
        assert_eq!(
            obs_chat_kick_parse(ping.as_ptr(), &mut timeout, &mut event),
            OBS_CHAT_KICK_PING
        );
        assert_eq!(
            obs_chat_kick_parse(msg.as_ptr(), &mut timeout, &mut event),
            OBS_CHAT_KICK_CHAT
        );
        assert_eq!(obs_chat_event_kind(event), OBS_CHAT_EVENT_MESSAGE);
        assert_eq!(s(obs_chat_event_string(event, OBS_CHAT_FIELD_DISPLAY)), "A");
        assert_eq!(obs_chat_event_segment_count(event), 2);
        let mut kind = -1;
        let url = obs_chat_event_segment(event, 1, &mut kind);
        assert_eq!(
            (kind, s(url)),
            (
                OBS_CHAT_SEGMENT_THIRD_PARTY,
                "https://files.kick.com/emotes/1/fullsize".to_owned()
            )
        );
        obs_chat_event_free(event);
        assert_eq!(
            obs_chat_kick_parse(error.as_ptr(), &mut timeout, &mut event),
            OBS_CHAT_KICK_ERROR
        );
        assert_eq!(obs_chat_event_kind(event), OBS_CHAT_EVENT_NOTICE);
        assert_eq!(s(obs_chat_event_string(event, OBS_CHAT_FIELD_TEXT)), "nope");
        obs_chat_event_free(event);

        assert!(s(obs_chat_kick_url()).starts_with("wss://ws-us2.pusher.com/app/"));
        assert_eq!(
            s(obs_chat_kick_pong()),
            r#"{"event":"pusher:pong","data":{}}"#
        );
        let room = CString::new("27670567").unwrap();
        let sub = obs_chat_kick_subscribe(room.as_ptr());
        assert!(s(sub).contains("chatrooms.27670567.v2"));
        obs_chat_string_free(sub);
        let channel = CString::new(r#"{"chatroom":{"id":9}}"#).unwrap();
        let id = obs_chat_kick_chatroom_id(channel.as_ptr());
        assert_eq!(s(id), "9");
        obs_chat_string_free(id);

        let mut value = std::ptr::null_mut();
        let typed = CString::new("kick.com/XQC").unwrap();
        assert_eq!(
            obs_chat_kick_normalize(typed.as_ptr(), &mut value),
            OBS_CHAT_KICK_SLUG
        );
        assert_eq!(s(value), "xqc");
        obs_chat_string_free(value);
        assert_eq!(
            obs_chat_kick_normalize(room.as_ptr(), &mut value),
            OBS_CHAT_KICK_CHATROOM
        );
        obs_chat_string_free(value);
        let bad = CString::new("no way").unwrap();
        assert_eq!(obs_chat_kick_normalize(bad.as_ptr(), &mut value), 0);
        assert!(value.is_null());
    }
}

#[test]
fn moderation_through_c() {
    use obs_chat::ffi::{
        OBS_CHAT_COMMAND_BAN, OBS_CHAT_COMMAND_NONE, OBS_CHAT_COMMAND_RAID, obs_chat_ban_body,
        obs_chat_command, obs_chat_helix_error, obs_chat_user,
    };
    let timeout = CString::new("/timeout Bad 5m rude").unwrap();
    let raid = CString::new("/raid pal").unwrap();
    let chat = CString::new("hi").unwrap();
    let user = CString::new(r#"{"data":[{"id":"42","display_name":"Pal"}]}"#).unwrap();
    let error = CString::new(r#"{"message":"no"}"#).unwrap();
    let id = CString::new("42").unwrap();
    // SAFETY: live C strings and out-pointers; every string is freed once.
    unsafe {
        let (mut who, mut reason) = (std::ptr::null_mut(), std::ptr::null_mut());
        let mut seconds = 0u32;
        let mut run = |t: &CString| {
            let kind = obs_chat_command(t.as_ptr(), &mut who, &mut reason, &mut seconds);
            let got = (kind, s(who), s(reason), seconds);
            obs_chat_string_free(who);
            obs_chat_string_free(reason);
            got
        };
        assert_eq!(
            run(&timeout),
            (OBS_CHAT_COMMAND_BAN, "bad".into(), "rude".into(), 300)
        );
        assert_eq!(
            run(&raid),
            (OBS_CHAT_COMMAND_RAID, "pal".into(), String::new(), 0)
        );
        assert_eq!(run(&chat).0, OBS_CHAT_COMMAND_NONE);

        let body = obs_chat_ban_body(id.as_ptr(), 60, std::ptr::null());
        assert_eq!(s(body), r#"{"data":{"duration":60,"user_id":"42"}}"#);
        obs_chat_string_free(body);
        assert!(obs_chat_ban_body(std::ptr::null(), 0, std::ptr::null()).is_null());

        let mut found = std::ptr::null_mut();
        let mut name = std::ptr::null_mut();
        assert!(obs_chat_user(user.as_ptr(), &mut found, &mut name));
        assert_eq!((s(found), s(name)), ("42".into(), "Pal".into()));
        obs_chat_string_free(found);
        obs_chat_string_free(name);
        assert!(!obs_chat_user(chat.as_ptr(), &mut found, &mut name));
        let why = obs_chat_helix_error(error.as_ptr());
        assert_eq!(s(why), "no");
        obs_chat_string_free(why);
    }
}

//! Twitch sign-in answers (device code grant, refresh, validate).

use obs_chat::twitch_auth::{
    DeviceCode, TokenOutcome, parse_device_code, parse_token, parse_validate, valid_client_id,
};

#[test]
fn device_code_answer() {
    let json = r#"{"device_code":"ABcd1234","expires_in":1800,"interval":5,
        "user_code":"ABCDEFGH","verification_uri":"https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH"}"#;
    assert_eq!(
        parse_device_code(json),
        Some(DeviceCode {
            device_code: "ABcd1234".into(),
            user_code: "ABCDEFGH".into(),
            verification_uri: "https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH"
                .into(),
            interval: 5,
            expires_in: 1800,
        })
    );
    let zero = r#"{"device_code":"a","user_code":"b","verification_uri":"https://x","interval":0}"#;
    assert_eq!(parse_device_code(zero).map(|d| d.interval), Some(1));
    // A page that is not https is not opened.
    let http = r#"{"device_code":"a","user_code":"b","verification_uri":"http://x"}"#;
    assert_eq!(parse_device_code(http), None);
    assert_eq!(
        parse_device_code(r#"{"status":400,"message":"invalid client"}"#),
        None
    );
    assert_eq!(parse_device_code("not json"), None);
}

#[test]
fn token_answers() {
    assert_eq!(
        parse_token(
            200,
            r#"{"access_token":"tok","expires_in":14124,"refresh_token":"ref","scope":[],"token_type":"bearer"}"#
        ),
        TokenOutcome::Granted {
            access_token: "tok".into(),
            refresh_token: "ref".into(),
            expires_in: 14124,
        }
    );
    assert_eq!(
        parse_token(400, r#"{"status":400,"message":"authorization_pending"}"#),
        TokenOutcome::Pending
    );
    assert_eq!(
        parse_token(400, r#"{"error":"slow_down"}"#),
        TokenOutcome::SlowDown
    );
    assert_eq!(
        parse_token(400, r#"{"status":400,"message":"invalid device code"}"#),
        TokenOutcome::Restart
    );
    assert_eq!(
        parse_token(400, r#"{"status":400,"message":"Invalid refresh token"}"#),
        TokenOutcome::Restart
    );
    assert_eq!(parse_token(401, ""), TokenOutcome::Restart);
    assert_eq!(
        parse_token(503, ""),
        TokenOutcome::Failed("HTTP 503".into())
    );
    assert_eq!(
        parse_token(500, r#"{"message":"internal"}"#),
        TokenOutcome::Failed("internal".into())
    );
    assert_eq!(
        parse_token(200, r#"{"token_type":"bearer"}"#),
        TokenOutcome::Failed("no access token".into())
    );
}

#[test]
fn validate_answer() {
    let json = r#"{"client_id":"abc","login":"indicouch","scopes":[],"user_id":"141981764","expires_in":5520838}"#;
    assert_eq!(
        parse_validate(json),
        Some(("141981764".to_owned(), "indicouch".to_owned()))
    );
    assert_eq!(
        parse_validate(r#"{"status":401,"message":"invalid access token"}"#),
        None
    );
}

#[test]
fn client_ids() {
    assert!(valid_client_id("wbmytr93xzw8zbg0p1izqyzzc5mbiz"));
    assert!(!valid_client_id(""));
    assert!(!valid_client_id("ABC"));
    assert!(!valid_client_id("abc\"; system(1)"));
    assert!(!valid_client_id(&"a".repeat(65)));
}

#[test]
fn send_needs_the_write_scope() {
    use obs_chat::twitch_auth::validate_has_scope;
    let old = r#"{"client_id":"x","login":"indicouch","scopes":["chat:read"],"user_id":"12345"}"#;
    let new = r#"{"login":"indicouch","scopes":["chat:read","user:write:chat"],"user_id":"12345"}"#;
    assert!(!validate_has_scope(old, "user:write:chat"));
    assert!(validate_has_scope(new, "user:write:chat"));
    assert!(!validate_has_scope("not json", "user:write:chat"));
    assert!(!validate_has_scope(r#"{"scopes":null}"#, "user:write:chat"));
}

#[test]
fn send_body_is_helix_json() {
    use obs_chat::twitch_auth::{MAX_MESSAGE_CHARS, send_body};
    assert_eq!(
        send_body("111", "222", "  hi \"chat\"  ").as_deref(),
        Some(r#"{"broadcaster_id":"111","message":"hi \"chat\"","sender_id":"222"}"#)
    );
    // Nothing to send, or ids that aren't Twitch ids.
    assert_eq!(send_body("111", "222", "   "), None);
    assert_eq!(send_body("", "222", "hi"), None);
    assert_eq!(send_body("111", "2x2", "hi"), None);
    // Twitch's limit is 500 characters, not bytes.
    let long = "é".repeat(MAX_MESSAGE_CHARS);
    assert!(send_body("111", "222", &long).is_some());
    assert_eq!(send_body("111", "222", &format!("{long}e")), None);
    // One line: a newline would be a second message on IRC.
    assert_eq!(
        send_body("1", "2", "a\nb").as_deref(),
        Some(r#"{"broadcaster_id":"1","message":"a b","sender_id":"2"}"#)
    );
}

#[test]
fn send_answers() {
    use obs_chat::twitch_auth::{SendOutcome, parse_send};
    let sent = r#"{"data":[{"message_id":"abc","is_sent":true,"drop_reason":null}]}"#;
    assert_eq!(parse_send(200, sent), SendOutcome::Sent);
    let dropped = r#"{"data":[{"message_id":"","is_sent":false,
        "drop_reason":{"code":"msg_duplicate","message":"Your message is identical to the one you sent less than 30 seconds ago."}}]}"#;
    assert_eq!(
        parse_send(200, dropped),
        SendOutcome::Dropped(
            "Your message is identical to the one you sent less than 30 seconds ago.".into()
        )
    );
    let expired = r#"{"error":"Unauthorized","status":401,"message":"Invalid OAuth token"}"#;
    assert_eq!(parse_send(401, expired), SendOutcome::Unauthorized);
    let scope =
        r#"{"error":"Unauthorized","status":401,"message":"Missing scope: user:write:chat"}"#;
    assert_eq!(parse_send(401, scope), SendOutcome::MissingScope);
    let banned =
        r#"{"error":"Forbidden","status":403,"message":"The sender is banned from the channel."}"#;
    assert_eq!(
        parse_send(403, banned),
        SendOutcome::Failed("The sender is banned from the channel.".into())
    );
    assert_eq!(parse_send(500, ""), SendOutcome::Failed(String::new()));
}

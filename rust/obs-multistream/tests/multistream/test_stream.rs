//! Test Stream: the key that sends the main stream to Twitch's bandwidth
//! test, which viewers do not see. Never a key for anything else: a wrong
//! answer here would put the user live.

use obs_multistream::test_stream_key;

const TWITCH: &str = "rtmp://live.twitch.tv/app";

#[test]
fn twitch_keys_get_the_test_flag() {
    let want = Some("live_1_abc?bandwidthtest=true".to_owned());
    assert_eq!(test_stream_key("Twitch", "auto", "live_1_abc"), want);
    assert_eq!(test_stream_key("", TWITCH, " live_1_abc "), want);
    assert_eq!(
        test_stream_key("Twitch", "", "live_1_abc?x=1"),
        Some("live_1_abc?x=1&bandwidthtest=true".into())
    );
    assert_eq!(
        test_stream_key("Twitch", "", "live_1_abc?bandwidthtest=true"),
        want
    );
    assert_eq!(
        test_stream_key("Twitch", "", "live_1_abc?bandwidthtest=false&x=1"),
        Some("live_1_abc?x=1&bandwidthtest=true".into())
    );
}

#[test]
fn nothing_else_can_be_tested() {
    assert_eq!(test_stream_key("Twitch", TWITCH, "  "), None);
    assert_eq!(test_stream_key("YouTube - RTMPS", "", "key"), None);
    assert_eq!(test_stream_key("", "rtmp://my.server/app", "key"), None);
    let kick = "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/";
    assert_eq!(test_stream_key("", kick, "key"), None);
    assert_eq!(test_stream_key("Kick", kick, "key"), None);
}

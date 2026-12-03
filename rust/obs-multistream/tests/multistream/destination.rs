//! Platform presets, validation, duplicates and the upload estimate.

use obs_multistream::{Platform, Problem, check_destination, same_destination, upload_kbps};

#[test]
fn presets_are_secure_or_known_ingests() {
    assert_eq!(Platform::Twitch.server(), "rtmp://live.twitch.tv/app");
    assert_eq!(
        Platform::YouTube.server(),
        "rtmps://a.rtmps.youtube.com:443/live2"
    );
    assert_eq!(
        Platform::Kick.server(),
        "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/"
    );
    assert_eq!(
        Platform::Facebook.server(),
        "rtmps://rtmp-api.facebook.com:443/rtmp/"
    );
    assert_eq!(Platform::Custom.server(), "");
    for p in Platform::ALL {
        assert_eq!(Platform::from_index(p.index()), p);
        assert!(!p.name().is_empty());
        if p != Platform::Custom {
            assert_eq!(check_destination(p.server(), "abc"), Problem::None, "{p:?}");
        }
    }
    assert_eq!(Platform::from_index(99), Platform::Custom);
}

#[test]
fn detects_the_platform_from_the_server() {
    assert_eq!(
        Platform::detect("rtmp://live-hkg.twitch.tv/app"),
        Platform::Twitch
    );
    assert_eq!(
        Platform::detect("rtmps://jfk.contribute.live-video.net/app"),
        Platform::Twitch
    );
    assert_eq!(
        Platform::detect("rtmp://a.rtmp.youtube.com/live2"),
        Platform::YouTube
    );
    assert_eq!(
        Platform::detect("RTMPS://B.RTMPS.YOUTUBE.COM:443/live2?backup=1"),
        Platform::YouTube
    );
    assert_eq!(
        Platform::detect("rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/"),
        Platform::Kick
    );
    assert_eq!(
        Platform::detect("rtmps://live-api-s.facebook.com:443/rtmp/"),
        Platform::Facebook
    );
    assert_eq!(Platform::detect("rtmp://my.server/live"), Platform::Custom);
    // A host that only contains a platform's name is not that platform.
    assert_eq!(
        Platform::detect("rtmp://nottwitch.tv.evil/app"),
        Platform::Custom
    );
    assert_eq!(Platform::detect(""), Platform::Custom);
}

#[test]
fn checks_the_server_and_key() {
    assert_eq!(check_destination("rtmp://h/app", "k"), Problem::None);
    assert_eq!(
        check_destination("  rtmps://h:443/app/  ", " k "),
        Problem::None
    );
    assert_eq!(check_destination("", "k"), Problem::EmptyServer);
    assert_eq!(check_destination("   ", "k"), Problem::EmptyServer);
    assert_eq!(check_destination("http://h/app", "k"), Problem::BadScheme);
    assert_eq!(check_destination("srt://h:9000", "k"), Problem::BadScheme);
    assert_eq!(
        check_destination("live.twitch.tv/app", "k"),
        Problem::BadScheme
    );
    assert_eq!(check_destination("rtmp://", "k"), Problem::NoHost);
    assert_eq!(check_destination("rtmp:///app", "k"), Problem::NoHost);
    assert_eq!(check_destination("rtmp://h/app", ""), Problem::EmptyKey);
    assert_eq!(check_destination("rtmp://h/app", "  "), Problem::EmptyKey);
    assert_eq!(
        check_destination("rtmp://h/app", "live_1 2"),
        Problem::KeyHasSpace
    );
    assert_eq!(
        check_destination("rtmp://h a/app", "k"),
        Problem::ServerHasSpace
    );
}

#[test]
fn same_destination_kicks_the_other_off() {
    // The same ingest and key, written differently.
    assert!(same_destination(
        "rtmp://Live.Twitch.tv/app/",
        "live_1",
        "rtmp://live.twitch.tv/app",
        " live_1 "
    ));
    // Two Twitch ingests with one key are one channel.
    assert!(same_destination(
        "rtmp://live-hkg.twitch.tv/app",
        "live_1",
        "rtmp://live.twitch.tv/app",
        "live_1"
    ));
    assert!(!same_destination(
        "rtmp://live.twitch.tv/app",
        "live_1",
        "rtmp://live.twitch.tv/app",
        "live_2"
    ));
    // The same key on two custom servers is two destinations.
    assert!(!same_destination(
        "rtmp://a.example/live",
        "k",
        "rtmp://b.example/live",
        "k"
    ));
    assert!(same_destination(
        "rtmp://a.example/live",
        "k",
        "RTMP://A.example/live//",
        "k"
    ));
    // The path is part of a custom destination.
    assert!(!same_destination(
        "rtmp://a.example/one",
        "k",
        "rtmp://a.example/two",
        "k"
    ));
    assert!(!same_destination("", "", "", ""));
}

#[test]
fn upload_counts_every_destination_with_overhead() {
    // 6000 + 160 kbps to three places, plus 10% for the protocol.
    assert_eq!(upload_kbps(6000, 160, 3), 20_328);
    assert_eq!(upload_kbps(2500, 128, 1), 2891);
    assert_eq!(upload_kbps(2500, 128, 0), 0);
    assert_eq!(upload_kbps(u32::MAX, u32::MAX, u32::MAX), u32::MAX);
}

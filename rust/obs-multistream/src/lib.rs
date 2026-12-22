//! DROBS multi-streaming: send the main stream to more platforms at once.
//!
//! The extra destinations reuse the main stream's encoders, so they cost
//! upload bandwidth only. This crate holds the pure decisions: platform
//! presets, checking a destination, spotting two destinations that are the
//! same channel (they would kick each other off), and the upload estimate.
//! The frontend (`frontend/docks/MultistreamDock.cpp.hpp`) runs the outputs.
//! The C ABI is in [`ffi`].

pub mod ffi;

/// The platforms the destination dialog offers.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Platform {
    Custom,
    Twitch,
    YouTube,
    Kick,
    Facebook,
}

impl Platform {
    pub const ALL: [Platform; 5] = [
        Platform::Custom,
        Platform::Twitch,
        Platform::YouTube,
        Platform::Kick,
        Platform::Facebook,
    ];

    pub fn index(self) -> i32 {
        match self {
            Platform::Custom => 0,
            Platform::Twitch => 1,
            Platform::YouTube => 2,
            Platform::Kick => 3,
            Platform::Facebook => 4,
        }
    }

    /// The platform at `index`; Custom for anything unknown.
    pub fn from_index(index: i32) -> Self {
        Self::ALL
            .into_iter()
            .find(|p| p.index() == index)
            .unwrap_or(Platform::Custom)
    }

    pub fn name(self) -> &'static str {
        match self {
            Platform::Custom => "Custom",
            Platform::Twitch => "Twitch",
            Platform::YouTube => "YouTube",
            Platform::Kick => "Kick",
            Platform::Facebook => "Facebook",
        }
    }

    /// The ingest the dialog fills in. Twitch's routes to the nearest
    /// server; the others are the secure (RTMPS) ingests the platforms
    /// publish. Kick shows its Stream URL in the dashboard, and the dialog
    /// keeps the field editable for when it differs.
    pub fn server(self) -> &'static str {
        match self {
            Platform::Custom => "",
            Platform::Twitch => "rtmp://live.twitch.tv/app",
            Platform::YouTube => "rtmps://a.rtmps.youtube.com:443/live2",
            Platform::Kick => "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/",
            Platform::Facebook => "rtmps://rtmp-api.facebook.com:443/rtmp/",
        }
    }

    /// The platform a server URL belongs to, by its host.
    pub fn detect(server: &str) -> Self {
        let url = Url::parse(server);
        let host = url.host_name();
        let is = |domain: &str| host == domain || host.ends_with(&format!(".{domain}"));
        if host.starts_with("fa723fc1b171.") && is("live-video.net") {
            Platform::Kick
        } else if is("twitch.tv") || is("contribute.live-video.net") {
            Platform::Twitch
        } else if is("youtube.com") {
            Platform::YouTube
        } else if is("facebook.com") {
            Platform::Facebook
        } else {
            Platform::Custom
        }
    }
}

/// A server URL split into what the checks need: lowercase scheme and
/// host (with any port), and the rest as typed.
struct Url {
    scheme: Option<String>,
    host: String,
    rest: String,
}

impl Url {
    fn parse(server: &str) -> Self {
        let server = server.trim();
        let (scheme, after) = match server.split_once("://") {
            Some((scheme, after)) => (Some(scheme.to_ascii_lowercase()), after),
            None => (None, server),
        };
        let end = after.find(['/', '?']).unwrap_or(after.len());
        let (host, rest) = after.split_at(end);
        Self {
            scheme,
            host: host.to_ascii_lowercase(),
            rest: rest.to_owned(),
        }
    }

    /// The host without its port.
    fn host_name(&self) -> &str {
        self.host.split(':').next().unwrap_or("")
    }

    /// One spelling per destination: lowercase scheme and host, no
    /// trailing slashes.
    fn normalized(&self) -> String {
        let scheme = self.scheme.as_deref().unwrap_or("");
        format!(
            "{scheme}://{}{}",
            self.host,
            self.rest.trim_end_matches('/')
        )
    }
}

/// What is wrong with a destination, if anything.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Problem {
    None,
    EmptyServer,
    BadScheme,
    NoHost,
    ServerHasSpace,
    EmptyKey,
    KeyHasSpace,
}

/// Whether `server` and `key` can be streamed to. The extra destinations
/// use libobs' RTMP output, which speaks RTMP and RTMPS.
pub fn check_destination(server: &str, key: &str) -> Problem {
    let server = server.trim();
    let key = key.trim();
    if server.is_empty() {
        return Problem::EmptyServer;
    }
    if server.contains(char::is_whitespace) {
        return Problem::ServerHasSpace;
    }
    let url = Url::parse(server);
    if !matches!(url.scheme.as_deref(), Some("rtmp" | "rtmps")) {
        return Problem::BadScheme;
    }
    if url.host_name().is_empty() {
        return Problem::NoHost;
    }
    if key.is_empty() {
        return Problem::EmptyKey;
    }
    if key.contains(char::is_whitespace) {
        return Problem::KeyHasSpace;
    }
    Problem::None
}

/// Whether two destinations are one channel, so that streaming to both
/// would make the platform drop one of them. A known platform's key is the
/// channel, whatever ingest it goes to; a custom destination is its server
/// and key.
pub fn same_destination(a_server: &str, a_key: &str, b_server: &str, b_key: &str) -> bool {
    let (a_key, b_key) = (a_key.trim(), b_key.trim());
    if a_key.is_empty() || a_key != b_key {
        return false;
    }
    let platform = Platform::detect(a_server);
    if platform != Platform::Custom && platform == Platform::detect(b_server) {
        return true;
    }
    Url::parse(a_server).normalized() == Url::parse(b_server).normalized()
}

/// The upload, in kbps, that sending a `video_kbps` + `audio_kbps` stream
/// to `outputs` places needs, with 10% for RTMP's own overhead.
pub fn upload_kbps(video_kbps: u32, audio_kbps: u32, outputs: u32) -> u32 {
    let total = (u128::from(video_kbps) + u128::from(audio_kbps)) * u128::from(outputs);
    u32::try_from((total * 11 + 5) / 10).unwrap_or(u32::MAX)
}

/// The key that sends the main stream to Twitch's bandwidth test (viewers
/// don't see it, the channel doesn't go live), or `None` when this service
/// has no such test: only Twitch does. `service` is the service's name in
/// Settings, empty for a custom server.
pub fn test_stream_key(service: &str, server: &str, key: &str) -> Option<String> {
    let twitch = service.trim() == "Twitch"
        || (service.trim().is_empty() && Platform::detect(server) == Platform::Twitch);
    let key = key.trim();
    if !twitch || key.is_empty() {
        return None;
    }
    let (name, query) = key.split_once('?').unwrap_or((key, ""));
    let mut parts: Vec<&str> = query
        .split('&')
        .filter(|p| !p.is_empty() && p.split('=').next() != Some("bandwidthtest"))
        .collect();
    parts.push("bandwidthtest=true");
    Some(format!("{name}?{}", parts.join("&")))
}

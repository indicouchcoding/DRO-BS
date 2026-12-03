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
        0
    }

    pub fn from_index(_index: i32) -> Self {
        Platform::Custom
    }

    pub fn name(self) -> &'static str {
        ""
    }

    pub fn server(self) -> &'static str {
        ""
    }

    pub fn detect(_server: &str) -> Self {
        Platform::Custom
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

pub fn check_destination(_server: &str, _key: &str) -> Problem {
    Problem::None
}

pub fn same_destination(_a_server: &str, _a_key: &str, _b_server: &str, _b_key: &str) -> bool {
    false
}

pub fn upload_kbps(_video_kbps: u32, _audio_kbps: u32, _outputs: u32) -> u32 {
    0
}

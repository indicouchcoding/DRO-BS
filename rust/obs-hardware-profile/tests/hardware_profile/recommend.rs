//! Tiers, encoder choice and recommended output settings.

use obs_hardware_profile::{Encoder, Hardware, Tier, X264Preset, recommend, scaled_output};

fn pc(physical: u32, logical: u32, ram_mb: u64) -> Hardware {
    Hardware {
        physical_cores: physical,
        logical_cores: logical,
        ram_mb,
        monitor_cx: 1920,
        monitor_cy: 1080,
        ..Hardware::default()
    }
}

/// The owner's reference PC: i7-8700K, RTX 2060, 64 GB.
#[test]
fn reference_pc_is_high_tier_on_nvenc() {
    let r = recommend(&Hardware {
        nvenc: true,
        ..pc(6, 12, 65_456)
    });
    assert_eq!(r.tier, Tier::High);
    assert_eq!(r.encoder, Encoder::Nvenc);
    assert_eq!((r.base_cx, r.base_cy), (1920, 1080));
    assert_eq!((r.output_cx, r.output_cy, r.fps), (1920, 1080, 60));
    assert_eq!(r.video_bitrate, 6000);
    assert!(!r.low_spec);
}

/// Hardware encoders in order: NVENC, then Quick Sync, then AMF, then Apple.
#[test]
fn encoder_order() {
    let all = Hardware {
        nvenc: true,
        qsv: true,
        amf: true,
        apple: true,
        ..pc(8, 16, 32_000)
    };
    assert_eq!(recommend(&all).encoder, Encoder::Nvenc);
    let no_nv = Hardware {
        nvenc: false,
        ..all
    };
    assert_eq!(recommend(&no_nv).encoder, Encoder::Qsv);
    let amd = Hardware {
        qsv: false,
        ..no_nv
    };
    assert_eq!(recommend(&amd).encoder, Encoder::Amf);
    let mac = Hardware { amf: false, ..amd };
    assert_eq!(recommend(&mac).encoder, Encoder::Apple);
    let none = Hardware {
        apple: false,
        ..mac
    };
    assert_eq!(recommend(&none).encoder, Encoder::X264);
}

/// Without a hardware encoder x264 runs, and fewer cores get a faster preset.
#[test]
fn x264_preset_follows_cores() {
    assert_eq!(
        recommend(&pc(2, 2, 4096)).x264_preset,
        X264Preset::Ultrafast
    );
    assert_eq!(
        recommend(&pc(2, 4, 8192)).x264_preset,
        X264Preset::Ultrafast
    );
    assert_eq!(
        recommend(&pc(4, 4, 8192)).x264_preset,
        X264Preset::Superfast
    );
    assert_eq!(
        recommend(&pc(4, 8, 16_384)).x264_preset,
        X264Preset::Superfast
    );
    assert_eq!(
        recommend(&pc(6, 12, 16_384)).x264_preset,
        X264Preset::Veryfast
    );
    assert_eq!(
        recommend(&pc(16, 32, 65_536)).x264_preset,
        X264Preset::Veryfast
    );
}

/// Few threads or little memory is the low tier: low-spec mode, 720p30.
#[test]
fn weak_pcs_are_low_tier() {
    for hw in [
        pc(4, 4, 16_384),
        pc(2, 4, 8192),
        Hardware {
            nvenc: true,
            ..pc(8, 16, 4096)
        },
        Hardware {
            qsv: true,
            ..pc(2, 4, 8192)
        },
    ] {
        let r = recommend(&hw);
        assert_eq!(r.tier, Tier::Low, "{hw:?}");
        assert!(r.low_spec, "{hw:?}");
        assert_eq!(r.fps, 30, "{hw:?}");
        assert!(r.output_cy <= 720, "{hw:?}");
    }
}

/// Two cores on x264 drop to 480p.
#[test]
fn dual_core_software_is_480p() {
    let r = recommend(&pc(2, 2, 4096));
    assert_eq!((r.output_cx, r.output_cy, r.fps), (854, 480, 30));
    assert_eq!(r.video_bitrate, 1500);
}

/// A capable CPU without a hardware encoder is mid tier: 720p30 on x264.
#[test]
fn software_only_is_at_most_mid() {
    let r = recommend(&pc(8, 16, 32_768));
    assert_eq!(r.tier, Tier::Mid);
    assert_eq!(r.encoder, Encoder::X264);
    assert_eq!((r.output_cx, r.output_cy, r.fps), (1280, 720, 30));
    assert_eq!(r.video_bitrate, 3000);
    assert!(!r.low_spec);
}

/// A hardware encoder with 8 GB of memory is mid tier: 720p60.
#[test]
fn mid_tier_with_hardware_encoder_is_720p60() {
    let r = recommend(&Hardware {
        amf: true,
        ..pc(4, 8, 8192)
    });
    assert_eq!(r.tier, Tier::Mid);
    assert_eq!((r.output_cx, r.output_cy, r.fps), (1280, 720, 60));
    assert_eq!(r.video_bitrate, 4500);
}

/// The output keeps the monitor's shape, never upscales, and stays even.
#[test]
fn output_keeps_aspect_and_never_upscales() {
    assert_eq!(scaled_output(1920, 1080, 720), (1280, 720));
    assert_eq!(scaled_output(3440, 1440, 720), (1720, 720));
    assert_eq!(scaled_output(1366, 768, 720), (1280, 720));
    assert_eq!(scaled_output(1280, 720, 1080), (1280, 720));
    assert_eq!(scaled_output(1024, 600, 720), (1024, 600));
    assert_eq!(scaled_output(1920, 1080, 480), (854, 480));
    assert_eq!(scaled_output(1600, 900, 720), (1280, 720));
    let (w, h) = scaled_output(1366, 768, 480);
    assert_eq!((w % 2, h % 2), (0, 0));
}

/// An unknown monitor (0x0) counts as 1920x1080.
#[test]
fn unknown_monitor_is_1080p() {
    let r = recommend(&Hardware {
        monitor_cx: 0,
        monitor_cy: 0,
        nvenc: true,
        ..pc(6, 12, 32_768)
    });
    assert_eq!((r.base_cx, r.base_cy), (1920, 1080));
}

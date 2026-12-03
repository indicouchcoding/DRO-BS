include_guard(DIRECTORY)

# DROBS on weak PCs: hardware tiers, the encoder auto-pick, recommended
# settings and the live dropped-frames warning. The decisions are
# rust/obs-hardware-profile, linked into the frontend through the frontend's
# staticlib rust/obs-frontend (frontend-rust.cmake). Without the frontend's
# Rust, HardwareProfile.cpp falls back to plain defaults and no warning.
if(TARGET obs_frontend-static)
  obs_frontend_add_sources(HARDWARE_PROFILE_RUST_HEADER)
  target_enable_feature(obs-studio "DROBS hardware profile and drop warning" OBS_HARDWARE_PROFILE)
else()
  target_disable_feature(obs-studio "DROBS hardware profile and drop warning (cargo not found)")
endif()

obs_frontend_add_sources(HARDWARE_PROFILE)

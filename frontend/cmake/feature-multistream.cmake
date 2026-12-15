include_guard(DIRECTORY)

# DROBS multi-streaming: the Multistream dock sends the main stream to more
# platforms, reusing its encoders. The decisions are rust/obs-multistream,
# linked into the frontend through the frontend's staticlib rust/obs-frontend
# (frontend-rust.cmake). Without the frontend's Rust there is no dock.
if(TARGET obs_frontend-static)
  obs_frontend_add_sources(MULTISTREAM_RUST_HEADER)
  obs_frontend_add_sources(MULTISTREAM)
  target_enable_feature(obs-studio "DROBS multi-streaming" OBS_MULTISTREAM)
else()
  target_disable_feature(obs-studio "DROBS multi-streaming (cargo not found)")
endif()

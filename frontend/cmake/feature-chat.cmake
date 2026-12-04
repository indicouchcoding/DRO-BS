include_guard(DIRECTORY)

# DROBS native chat: the Chat dock reads Twitch chat over IRC, without a
# browser. Lines are parsed by rust/obs-chat, linked into the frontend through
# the frontend's staticlib rust/obs-frontend (frontend-rust.cmake). Without the
# frontend's Rust there is no dock.
if(TARGET obs_frontend-static)
  obs_frontend_add_sources(CHAT_RUST_HEADER)
  obs_frontend_add_sources(CHAT)
  target_enable_feature(obs-studio "DROBS native chat" OBS_CHAT)
else()
  target_disable_feature(obs-studio "DROBS native chat (cargo not found)")
endif()

include_guard(DIRECTORY)

# DROBS native chat: the Chat dock reads Twitch chat over IRC, without a
# browser. Lines are parsed by rust/obs-chat, linked into the frontend through
# the frontend's staticlib rust/obs-frontend (frontend-rust.cmake). Without the
# frontend's Rust there is no dock.
if(TARGET obs_frontend-static)
  obs_frontend_add_sources(CHAT_RUST_HEADER)
  obs_frontend_add_sources(CHAT)
  target_enable_feature(obs-studio "DROBS native chat" OBS_CHAT)

  # The Chat dock's "Connect Twitch" (badge art) needs a Twitch app's Client
  # ID. It is public, not a secret; release builds get it from the
  # DROBS_TWITCH_CLIENT_ID repository secret (drobs-windows.yaml). Without
  # one, the dock reads chat as before and shows no Connect Twitch button.
  set(_drobs_twitch_client_id "$ENV{DROBS_TWITCH_CLIENT_ID}")
  if(_drobs_twitch_client_id MATCHES "^[a-z0-9]+$")
    target_compile_definitions(obs-studio PRIVATE DROBS_TWITCH_CLIENT_ID="${_drobs_twitch_client_id}")
    message(STATUS "DROBS chat: Twitch sign-in on")
  elseif(NOT _drobs_twitch_client_id STREQUAL "")
    message(WARNING "DROBS_TWITCH_CLIENT_ID is not a Twitch Client ID (a-z, 0-9): Twitch sign-in is off")
  endif()
else()
  target_disable_feature(obs-studio "DROBS native chat (cargo not found)")
endif()

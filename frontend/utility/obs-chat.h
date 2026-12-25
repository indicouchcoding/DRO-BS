#pragma once

/* C ABI of rust/obs-chat (src/ffi/mod.rs), linked into the frontend through
 * rust/obs-frontend when OBS_CHAT is defined. DROBS native chat: Twitch IRC
 * lines parsed into chat messages, alert events and moderation. Strings
 * are UTF-8. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBS_CHAT_EVENT_OTHER 0
#define OBS_CHAT_EVENT_PING 1
#define OBS_CHAT_EVENT_RECONNECT 2
#define OBS_CHAT_EVENT_JOINED 3
#define OBS_CHAT_EVENT_MESSAGE 4
#define OBS_CHAT_EVENT_SUB 5
#define OBS_CHAT_EVENT_GIFT 6
#define OBS_CHAT_EVENT_GIFT_BOMB 7
#define OBS_CHAT_EVENT_RAID 8
#define OBS_CHAT_EVENT_NOTICE 9
#define OBS_CHAT_EVENT_CLEAR_USER 10
#define OBS_CHAT_EVENT_CLEAR_ALL 11
#define OBS_CHAT_EVENT_DELETE 12
#define OBS_CHAT_EVENT_ROOM_STATE 13 /* on join: OBS_CHAT_FIELD_ROOM_ID */

#define OBS_CHAT_FIELD_ID 0
#define OBS_CHAT_FIELD_LOGIN 1
#define OBS_CHAT_FIELD_DISPLAY 2
#define OBS_CHAT_FIELD_COLOR 3
#define OBS_CHAT_FIELD_TEXT 4
#define OBS_CHAT_FIELD_SYSTEM_TEXT 5
#define OBS_CHAT_FIELD_BADGES 6 /* comma-separated: broadcaster,moderator,... */
#define OBS_CHAT_FIELD_PLAN 7
#define OBS_CHAT_FIELD_RECIPIENT 8
#define OBS_CHAT_FIELD_BADGE_VERSIONS 9 /* comma-separated set/version: subscriber/12,... */
#define OBS_CHAT_FIELD_ROOM_ID 10       /* the channel's Twitch user id */
#define OBS_CHAT_FIELD_USER_ID 11       /* the chatter's Twitch user id */

#define OBS_CHAT_NUMBER_BITS 0
#define OBS_CHAT_NUMBER_MONTHS 1
#define OBS_CHAT_NUMBER_COUNT 2 /* gifts, or a raid's viewers */
#define OBS_CHAT_NUMBER_ACTION 3 /* 1 for a /me message */

#define OBS_CHAT_SEGMENT_TEXT 0
#define OBS_CHAT_SEGMENT_EMOTE 1
#define OBS_CHAT_SEGMENT_THIRD_PARTY 2 /* 7TV/BTTV/FFZ: the string is its image URL */

/* obs_chat_event_segment_flags bits */
#define OBS_CHAT_SEGMENT_ANIMATED 1u
#define OBS_CHAT_SEGMENT_ZERO_WIDTH 2u /* drawn over the emote before it */

#define OBS_CHAT_PROVIDER_7TV 0
#define OBS_CHAT_PROVIDER_BTTV 1
#define OBS_CHAT_PROVIDER_FFZ 2
#define OBS_CHAT_PROVIDER_TWITCH 3 /* emote picker only */
#define OBS_CHAT_PROVIDER_KICK 4   /* marked in Kick messages; never listed */

#define OBS_CHAT_SCOPE_GLOBAL 0
#define OBS_CHAT_SCOPE_CHANNEL 1

struct obs_chat_event;
/* Third-party emotes and Twitch badge art for the channel being read. */
struct obs_chat_catalog;

/* Parses one line (without or with its CRLF); NULL for NULL or non-UTF-8.
 * Free with obs_chat_event_free. */
struct obs_chat_event *obs_chat_parse_twitch(const char *line);
/* Like obs_chat_parse_twitch; words that are catalog emotes become
 * OBS_CHAT_SEGMENT_THIRD_PARTY pieces. `catalog` may be NULL. */
struct obs_chat_event *obs_chat_parse_twitch_with(const char *line, const struct obs_chat_catalog *catalog);
int obs_chat_event_kind(const struct obs_chat_event *event);
/* An OBS_CHAT_FIELD_* string, valid until the event is freed. */
const char *obs_chat_event_string(const struct obs_chat_event *event, int field);
uint64_t obs_chat_event_number(const struct obs_chat_event *event, int number);
/* The message text in text and emote pieces; an emote's string is its
 * Twitch emote id. NULL past the end. */
size_t obs_chat_event_segment_count(const struct obs_chat_event *event);
const char *obs_chat_event_segment(const struct obs_chat_event *event, size_t index, int *kind);
/* A piece's emote name ("" for text) and OBS_CHAT_SEGMENT_* flag bits. */
const char *obs_chat_event_segment_name(const struct obs_chat_event *event, size_t index);
uint32_t obs_chat_event_segment_flags(const struct obs_chat_event *event, size_t index);
void obs_chat_event_free(struct obs_chat_event *event);

/* The channel login in a name, #name or twitch.tv URL; NULL if invalid. */
char *obs_chat_normalize_channel(const char *typed);
/* The lines that read `channel` anonymously; NULL for a bad channel. */
char *obs_chat_anonymous_login(const char *channel, uint32_t number);
void obs_chat_string_free(char *s);

struct obs_chat_catalog *obs_chat_catalog_new(void);
void obs_chat_catalog_free(struct obs_chat_catalog *catalog);
/* Replaces one OBS_CHAT_PROVIDER_*'s OBS_CHAT_SCOPE_* emotes with those in
 * its API response; returns how many it read (0 also clears them). */
size_t obs_chat_catalog_load(struct obs_chat_catalog *catalog, int provider, int scope, const char *json);
/* Replaces the global or channel Twitch badge art with a Helix
 * /chat/badges response; returns how many badge versions it read. */
size_t obs_chat_catalog_load_badges(struct obs_chat_catalog *catalog, int scope, const char *json);
/* A set/version badge's image URL (title in *title if not NULL); NULL when
 * unknown. Free both with obs_chat_string_free. */
char *obs_chat_catalog_badge(const struct obs_chat_catalog *catalog, const char *key, char **title);
/* Lists a Helix /chat/emotes/user or /chat/emotes/global response in the
 * emote picker (replacing, or with `append` adding a page); *cursor gets
 * the next page's cursor or NULL. Returns how many emotes it read. */
size_t obs_chat_catalog_load_twitch_emotes(struct obs_chat_catalog *catalog, const char *json, bool append,
					   char **cursor);
/* The emote picker's list, at most `limit`, names containing `filter`:
 * "provider\tname\turl\n" per emote. Free with obs_chat_string_free. */
char *obs_chat_catalog_picker(const struct obs_chat_catalog *catalog, const char *filter, size_t limit);

/* Stream info (DRO-BS): a Helix GET /channels answer's title, category
 * name and id (free each with obs_chat_string_free); false without one. */
bool obs_chat_channel_info(const char *json, char **title, char **category, char **category_id);
/* A GET /streams answer's viewers and start (seconds since 1970); false
 * when offline. */
bool obs_chat_stream_live(const char *json, uint64_t *viewers, int64_t *started_unix);
/* A GET /search/categories answer as "id\tname\tbox art URL\n" lines (the
 * URL may be empty). */
char *obs_chat_categories(const char *json);
/* Typed chat commands: Twitch doesn't run them when an app sends them as
 * chat. *name: the person's login (RAID, BAN, UNBAN) or the command (USAGE,
 * UNSUPPORTED); *reason and *seconds (0: for good) are a ban's. Free both
 * strings with obs_chat_string_free. */
#define OBS_CHAT_COMMAND_NONE 0 /* plain chat */
#define OBS_CHAT_COMMAND_RAID 1
#define OBS_CHAT_COMMAND_CANCEL_RAID 2
#define OBS_CHAT_COMMAND_BAN 3
#define OBS_CHAT_COMMAND_UNBAN 4
#define OBS_CHAT_COMMAND_CLEAR 5
#define OBS_CHAT_COMMAND_USAGE 6 /* no (valid) name or time */
#define OBS_CHAT_COMMAND_UNSUPPORTED 7
int obs_chat_command(const char *typed, char **name, char **reason, uint32_t *seconds);
/* The POST /moderation/bans body; NULL for a bad user id. */
char *obs_chat_ban_body(const char *user_id, uint32_t seconds, const char *reason);
/* A GET /users?login= answer's id and display name; false without one. */
bool obs_chat_user(const char *json, char **id, char **display);
/* Why Helix refused, in Twitch's words (maybe empty). */
char *obs_chat_helix_error(const char *json);
/* The PATCH /channels body; NULL for an empty or too long title. An empty
 * category_id keeps the category. */
char *obs_chat_channel_update_body(const char *title, const char *category_id);
/* New follows in a GET /channels/followers answer since *newest (-1 before
 * the first, which is only a baseline), one name per line, oldest first;
 * updates *newest. */
char *obs_chat_new_follows(const char *json, int64_t *newest);

/* WebSocket (DRO-BS: EventSub, Kick chat). The caller owns the TLS socket. */
#define OBS_CHAT_WS_NONE (-1)  /* no whole frame yet */
#define OBS_CHAT_WS_ERROR (-2) /* the peer broke the protocol: close */
struct obs_chat_ws_reader;
/* The HTTP upgrade request. Free with obs_chat_string_free. */
char *obs_chat_ws_handshake(const char *host, const char *path, const char *key);
/* A masked client frame; its size in *out_len. Free with obs_chat_ws_bytes_free. */
void *obs_chat_ws_frame(int opcode, const void *data, size_t len, uint32_t mask, size_t *out_len);
void obs_chat_ws_bytes_free(void *bytes, size_t len);
struct obs_chat_ws_reader *obs_chat_ws_reader_new(void);
void obs_chat_ws_reader_free(struct obs_chat_ws_reader *reader);
void obs_chat_ws_reader_push(struct obs_chat_ws_reader *reader, const void *data, size_t len);
/* The next whole message's opcode (payload freed with obs_chat_ws_bytes_free),
 * OBS_CHAT_WS_NONE or OBS_CHAT_WS_ERROR. */
int obs_chat_ws_reader_next(struct obs_chat_ws_reader *reader, void **payload, size_t *len);

/* Twitch EventSub messages. Texts a/b/c and the number, by kind:
 * WELCOME a=session id, number=keepalive seconds; RECONNECT a=url;
 * REVOKED a=subscription type; FOLLOW a=user;
 * REDEMPTION a=user b=reward c=user input, number=cost;
 * HYPE_TRAIN_BEGIN/END number=level; POLL_BEGIN/PREDICTION_BEGIN a=title;
 * POLL_END/PREDICTION_END a=title b=winner (empty if canceled). */
#define OBS_CHAT_EVENTSUB_OTHER 0
#define OBS_CHAT_EVENTSUB_WELCOME 1
#define OBS_CHAT_EVENTSUB_KEEPALIVE 2
#define OBS_CHAT_EVENTSUB_RECONNECT 3
#define OBS_CHAT_EVENTSUB_REVOKED 4
#define OBS_CHAT_EVENTSUB_FOLLOW 5
#define OBS_CHAT_EVENTSUB_REDEMPTION 6
#define OBS_CHAT_EVENTSUB_HYPE_TRAIN_BEGIN 7
#define OBS_CHAT_EVENTSUB_HYPE_TRAIN_END 8
#define OBS_CHAT_EVENTSUB_POLL_BEGIN 9
#define OBS_CHAT_EVENTSUB_POLL_END 10
#define OBS_CHAT_EVENTSUB_PREDICTION_BEGIN 11
#define OBS_CHAT_EVENTSUB_PREDICTION_END 12
/* Every non-NULL string out-pointer gets a string; free each with
 * obs_chat_string_free. */
int obs_chat_eventsub_parse(const char *json, char **id, char **a, char **b, char **c, int64_t *number);
/* "type\tbody\n" per Helix POST /eventsub/subscriptions to send. */
char *obs_chat_eventsub_subscriptions(const char *broadcaster_id, const char *user_id, const char *session_id);

/* Kick chat (DRO-BS), read-only over Kick's public Pusher socket. Kick's
 * events come as the same chat events Twitch gives (logins "kick:<slug>",
 * emotes as third-party segments). */
#define OBS_CHAT_KICK_OTHER 0
#define OBS_CHAT_KICK_CONNECTED 1 /* *timeout: seconds of quiet before a ping */
#define OBS_CHAT_KICK_PING 2      /* answer with obs_chat_kick_pong() */
#define OBS_CHAT_KICK_PONG 3
#define OBS_CHAT_KICK_SUBSCRIBED 4
#define OBS_CHAT_KICK_ERROR 5 /* *event: a NOTICE with the reason */
#define OBS_CHAT_KICK_CHAT 6  /* *event */
#define OBS_CHAT_KICK_SLUG 1
#define OBS_CHAT_KICK_CHATROOM 2
/* *event is NULL or freed with obs_chat_event_free. */
int obs_chat_kick_parse(const char *json, uint64_t *timeout, struct obs_chat_event **event);
/* Static strings; do not free. */
const char *obs_chat_kick_url(void);
const char *obs_chat_kick_ping(void);
const char *obs_chat_kick_pong(void);
/* Free with obs_chat_string_free. */
char *obs_chat_kick_subscribe(const char *chatroom_id);
/* A kick.com/api/v2/channels/<slug> answer's chatroom id, or NULL. */
char *obs_chat_kick_chatroom_id(const char *json);
/* OBS_CHAT_KICK_SLUG or _CHATROOM with *value, or 0 (*value NULL). */
int obs_chat_kick_normalize(const char *typed, char **value);

/* Twitch sign-in (device code grant, public client). */
#define OBS_CHAT_TOKEN_GRANTED 0
#define OBS_CHAT_TOKEN_PENDING 1   /* not approved yet: poll again */
#define OBS_CHAT_TOKEN_SLOW_DOWN 2 /* add 5 s to the poll interval */
#define OBS_CHAT_TOKEN_RESTART 3   /* expired, refused or revoked: sign in again */
#define OBS_CHAT_TOKEN_FAILED 4    /* try later; *access_token gets the reason */

/* Reads the oauth2/device answer; strings are owned (obs_chat_string_free). */
bool obs_chat_auth_device(const char *json, char **device_code, char **user_code, char **verification_uri,
			  uint64_t *interval, uint64_t *expires_in);
/* Reads an oauth2/token answer as OBS_CHAT_TOKEN_*. */
int obs_chat_auth_token(uint16_t status, const char *json, char **access_token, char **refresh_token,
			uint64_t *expires_in);
/* Reads oauth2/validate: the signed-in user's id and login. */
bool obs_chat_auth_validate(const char *json, char **user_id, char **login);
/* Whether the token a validate answer describes carries `scope`. */
bool obs_chat_auth_has_scope(const char *json, const char *scope);

/* Sending chat (Helix POST /helix/chat/messages, scope user:write:chat). */
#define OBS_CHAT_SEND_SENT 0
#define OBS_CHAT_SEND_DROPPED 1 /* *reason: why Twitch didn't post it */
#define OBS_CHAT_SEND_UNAUTHORIZED 2 /* refresh the token, try once more */
#define OBS_CHAT_SEND_MISSING_SCOPE 3 /* connect Twitch again */
#define OBS_CHAT_SEND_FAILED 4 /* *reason: Twitch's message, if any */

/* The request body; NULL when empty, too long or an id is bad (obs_chat_string_free). */
char *obs_chat_send_body(const char *broadcaster_id, const char *sender_id, const char *message);
/* OBS_CHAT_SEND_*; *reason (obs_chat_string_free) is set only when Twitch gave one. */
int obs_chat_send_result(uint16_t status, const char *json, char **reason);
bool obs_chat_auth_valid_client_id(const char *id);

/* 7TV cosmetics: name paints and badges from the channel's EventAPI stream. */
#define OBS_CHAT_PAINT_LINEAR 0
#define OBS_CHAT_PAINT_RADIAL 1
#define OBS_CHAT_PAINT_IMAGE 2 /* drawn as its first color */

struct obs_chat_paint;

/* The SSE URL for a channel's cosmetics; NULL for a bad room id. */
char *obs_chat_7tv_subscribe_url(const char *room_id);
/* Applies one stream `data:` payload; true when some chatter's look changed. */
bool obs_chat_catalog_apply_7tv(struct obs_chat_catalog *catalog, const char *json);
void obs_chat_catalog_clear_7tv_users(struct obs_chat_catalog *catalog);
/* A chatter's 7TV badge image URL (tooltip in *tooltip); NULL for none. */
char *obs_chat_catalog_7tv_badge(const struct obs_chat_catalog *catalog, const char *twitch_id, char **tooltip);
/* A chatter's paint, valid until the catalog changes; NULL for none. */
const struct obs_chat_paint *obs_chat_catalog_7tv_paint(const struct obs_chat_catalog *catalog, const char *twitch_id);
/* OBS_CHAT_PAINT_*, with its CSS angle (degrees) and whether it repeats. */
int obs_chat_paint_shape(const struct obs_chat_paint *paint, float *angle, bool *repeat);
/* Returns the stop count; stop `index` as position 0..1 and 0xRRGGBBAA. */
size_t obs_chat_paint_stop(const struct obs_chat_paint *paint, size_t index, float *at, uint32_t *rgba);
/* Returns the shadow count; shadow `index` as offset, blur radius, color. */
size_t obs_chat_paint_shadow(const struct obs_chat_paint *paint, size_t index, float *x, float *y, float *radius,
			     uint32_t *rgba);
/* The paint's id (obs_chat_string_free). */
char *obs_chat_paint_id(const struct obs_chat_paint *paint);

#ifdef __cplusplus
}
#endif

#pragma once

/* C ABI of rust/obs-chat (src/ffi/mod.rs), linked into the frontend through
 * rust/obs-frontend when OBS_CHAT is defined. DROBS native chat: Twitch IRC
 * lines parsed into chat messages, alert events and moderation. Strings
 * are UTF-8. */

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

#define OBS_CHAT_FIELD_ID 0
#define OBS_CHAT_FIELD_LOGIN 1
#define OBS_CHAT_FIELD_DISPLAY 2
#define OBS_CHAT_FIELD_COLOR 3
#define OBS_CHAT_FIELD_TEXT 4
#define OBS_CHAT_FIELD_SYSTEM_TEXT 5
#define OBS_CHAT_FIELD_BADGES 6 /* comma-separated: broadcaster,moderator,... */
#define OBS_CHAT_FIELD_PLAN 7
#define OBS_CHAT_FIELD_RECIPIENT 8

#define OBS_CHAT_NUMBER_BITS 0
#define OBS_CHAT_NUMBER_MONTHS 1
#define OBS_CHAT_NUMBER_COUNT 2 /* gifts, or a raid's viewers */
#define OBS_CHAT_NUMBER_ACTION 3 /* 1 for a /me message */

#define OBS_CHAT_SEGMENT_TEXT 0
#define OBS_CHAT_SEGMENT_EMOTE 1

struct obs_chat_event;

/* Parses one line (without or with its CRLF); NULL for NULL or non-UTF-8.
 * Free with obs_chat_event_free. */
struct obs_chat_event *obs_chat_parse_twitch(const char *line);
int obs_chat_event_kind(const struct obs_chat_event *event);
/* An OBS_CHAT_FIELD_* string, valid until the event is freed. */
const char *obs_chat_event_string(const struct obs_chat_event *event, int field);
uint64_t obs_chat_event_number(const struct obs_chat_event *event, int number);
/* The message text in text and emote pieces; an emote's string is its
 * Twitch emote id. NULL past the end. */
size_t obs_chat_event_segment_count(const struct obs_chat_event *event);
const char *obs_chat_event_segment(const struct obs_chat_event *event, size_t index, int *kind);
void obs_chat_event_free(struct obs_chat_event *event);

/* The channel login in a name, #name or twitch.tv URL; NULL if invalid. */
char *obs_chat_normalize_channel(const char *typed);
/* The lines that read `channel` anonymously; NULL for a bad channel. */
char *obs_chat_anonymous_login(const char *channel, uint32_t number);
void obs_chat_string_free(char *s);

#ifdef __cplusplus
}
#endif

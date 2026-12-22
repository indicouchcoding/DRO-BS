#pragma once

/* C ABI of rust/obs-multistream (src/ffi/mod.rs), linked into the frontend
 * through rust/obs-frontend when OBS_MULTISTREAM is defined. DROBS
 * multi-streaming: platform presets, destination checks, the duplicate
 * check and the upload estimate. Strings in are UTF-8 and may be NULL
 * (read as empty); strings out are static unless noted. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBS_MULTISTREAM_CUSTOM 0
#define OBS_MULTISTREAM_TWITCH 1
#define OBS_MULTISTREAM_YOUTUBE 2
#define OBS_MULTISTREAM_KICK 3
#define OBS_MULTISTREAM_FACEBOOK 4
#define OBS_MULTISTREAM_PLATFORM_COUNT 5

#define OBS_MULTISTREAM_OK 0
#define OBS_MULTISTREAM_PROBLEM_EMPTY_SERVER 1
#define OBS_MULTISTREAM_PROBLEM_BAD_SCHEME 2
#define OBS_MULTISTREAM_PROBLEM_NO_HOST 3
#define OBS_MULTISTREAM_PROBLEM_SERVER_HAS_SPACE 4
#define OBS_MULTISTREAM_PROBLEM_EMPTY_KEY 5
#define OBS_MULTISTREAM_PROBLEM_KEY_HAS_SPACE 6

/* The platform's name ("Custom" for an unknown one). */
const char *obs_multistream_platform_name(int platform);

/* The platform's preset server ("" for Custom). */
const char *obs_multistream_platform_server(int platform);

/* The OBS_MULTISTREAM_* platform a server URL belongs to. */
int obs_multistream_detect_platform(const char *server);

/* OBS_MULTISTREAM_OK, or the OBS_MULTISTREAM_PROBLEM_* with the destination. */
int obs_multistream_check(const char *server, const char *key);

/* Whether two destinations are one channel (streaming to both would make
 * the platform drop one). */
bool obs_multistream_same(const char *a_server, const char *a_key, const char *b_server, const char *b_key);

/* The upload in kbps a video + audio stream to `outputs` places needs. */
uint32_t obs_multistream_upload_kbps(uint32_t video_kbps, uint32_t audio_kbps, uint32_t outputs);

/* Test Stream: the key that sends the main stream to Twitch's bandwidth
 * test, which viewers don't see; NULL when the service has no such test
 * (only Twitch does). `service` is its name in Settings, empty for a custom
 * server. Free with obs_multistream_string_free. */
char *obs_multistream_test_key(const char *service, const char *server, const char *key);
void obs_multistream_string_free(char *s);

#ifdef __cplusplus
}
#endif

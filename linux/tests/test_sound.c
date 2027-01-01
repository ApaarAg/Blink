#include "sound.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                            \
    do {                                                                       \
        if (!(expr)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);    \
            exit(1);                                                           \
        }                                                                      \
    } while (0)

typedef struct {
    bool fail_file;
    bool fail_complete;
    bool fail_bell;
    int file_calls;
    int event_calls;
    int beep_calls;
    char last_file[4096];
    char last_event[64];
} MockAudio;

static void ignore_warnings(const gchar *log_domain,
                            GLogLevelFlags log_level,
                            const gchar *message,
                            gpointer user_data) {
    (void)log_domain;
    (void)log_level;
    (void)message;
    (void)user_data;
}

static bool mock_play_file(const char *path, void *user_data) {
    MockAudio *mock = user_data;
    mock->file_calls++;
    g_strlcpy(mock->last_file, path, sizeof(mock->last_file));
    return !mock->fail_file;
}

static bool mock_play_event(const char *event_id, void *user_data) {
    MockAudio *mock = user_data;
    mock->event_calls++;
    g_strlcpy(mock->last_event, event_id, sizeof(mock->last_event));
    if (strcmp(event_id, "complete") == 0) {
        return !mock->fail_complete;
    }
    if (strcmp(event_id, "bell") == 0) {
        return !mock->fail_bell;
    }
    return false;
}

static void mock_beep(void *user_data) {
    MockAudio *mock = user_data;
    mock->beep_calls++;
}

static const BlinkSoundBackend k_mock_backend = {
    .play_file = mock_play_file,
    .play_event = mock_play_event,
    .beep = mock_beep,
};

static void test_default_chime_when_no_custom_path(void) {
    MockAudio mock = {0};
    BlinkSoundResult res = blink_sound_play_with_backend("", &k_mock_backend, &mock);
    CHECK(res == BLINK_SOUND_PLAYED_DEFAULT_EVENT);
    CHECK(mock.file_calls == 0);
    CHECK(mock.event_calls == 1);
    CHECK(strcmp(mock.last_event, "complete") == 0);
    CHECK(mock.beep_calls == 0);

    MockAudio mock_null = {0};
    res = blink_sound_play_with_backend(NULL, &k_mock_backend, &mock_null);
    CHECK(res == BLINK_SOUND_PLAYED_DEFAULT_EVENT);
    CHECK(mock_null.file_calls == 0);
    CHECK(strcmp(mock_null.last_event, "complete") == 0);
}

static void test_missing_custom_path_falls_back_to_default(const char *tmp_dir) {
    guint handler_id = g_log_set_handler(NULL, G_LOG_LEVEL_WARNING,
                                         ignore_warnings, NULL);

    char *missing_path = g_build_filename(tmp_dir, "missing-chime.ogg", NULL);
    CHECK(!blink_sound_file_is_usable(missing_path));

    MockAudio mock = {0};
    BlinkSoundResult res =
        blink_sound_play_with_backend(missing_path, &k_mock_backend, &mock);
    CHECK(res == BLINK_SOUND_PLAYED_DEFAULT_EVENT);
    CHECK(mock.file_calls == 0);
    CHECK(mock.event_calls == 1);
    CHECK(strcmp(mock.last_event, "complete") == 0);
    CHECK(mock.beep_calls == 0);

    /* Directory path is not a regular file and must also fall back. */
    CHECK(!blink_sound_file_is_usable(tmp_dir));
    MockAudio mock_dir = {0};
    res = blink_sound_play_with_backend(tmp_dir, &k_mock_backend, &mock_dir);
    CHECK(res == BLINK_SOUND_PLAYED_DEFAULT_EVENT);
    CHECK(mock_dir.file_calls == 0);
    CHECK(strcmp(mock_dir.last_event, "complete") == 0);

    g_free(missing_path);
    g_log_remove_handler(NULL, handler_id);
}

static void test_valid_custom_path_and_backend_failure_fallback(
    const char *tmp_dir) {
    char *sound_file = g_build_filename(tmp_dir, "gentle-chime.ogg", NULL);
    CHECK(g_file_set_contents(sound_file, "OggS", 4, NULL));
    CHECK(blink_sound_file_is_usable(sound_file));

    MockAudio mock = {0};
    BlinkSoundResult res =
        blink_sound_play_with_backend(sound_file, &k_mock_backend, &mock);
    CHECK(res == BLINK_SOUND_PLAYED_CUSTOM);
    CHECK(mock.file_calls == 1);
    CHECK(strcmp(mock.last_file, sound_file) == 0);
    CHECK(mock.event_calls == 0);
    CHECK(mock.beep_calls == 0);

    /* If libcanberra fails to decode the custom file, fall back to default. */
    guint handler_id = g_log_set_handler(NULL, G_LOG_LEVEL_WARNING,
                                         ignore_warnings, NULL);
    MockAudio mock_fail = {.fail_file = true};
    res = blink_sound_play_with_backend(sound_file, &k_mock_backend, &mock_fail);
    CHECK(res == BLINK_SOUND_PLAYED_DEFAULT_EVENT);
    CHECK(mock_fail.file_calls == 1);
    CHECK(mock_fail.event_calls == 1);
    CHECK(strcmp(mock_fail.last_event, "complete") == 0);

    /* If both custom and "complete" fail, fall back to "bell", then beep. */
    MockAudio mock_bell = {.fail_file = true, .fail_complete = true};
    res = blink_sound_play_with_backend(sound_file, &k_mock_backend, &mock_bell);
    CHECK(res == BLINK_SOUND_PLAYED_FALLBACK_EVENT);
    CHECK(strcmp(mock_bell.last_event, "bell") == 0);

    MockAudio mock_beep = {
        .fail_file = true,
        .fail_complete = true,
        .fail_bell = true,
    };
    res = blink_sound_play_with_backend(sound_file, &k_mock_backend, &mock_beep);
    CHECK(res == BLINK_SOUND_PLAYED_BEEP);
    CHECK(mock_beep.beep_calls == 1);

    g_log_remove_handler(NULL, handler_id);
    g_unlink(sound_file);
    g_free(sound_file);
}

int main(void) {
    char *tmp_dir = g_dir_make_tmp("blink-sound-test-XXXXXX", NULL);
    CHECK(tmp_dir != NULL);

    test_default_chime_when_no_custom_path();
    test_missing_custom_path_falls_back_to_default(tmp_dir);
    test_valid_custom_path_and_backend_failure_fallback(tmp_dir);

    g_rmdir(tmp_dir);
    g_free(tmp_dir);
    printf("All sound tests passed.\n");
    return 0;
}

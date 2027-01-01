#include "sound.h"

#include <canberra.h>
#include <gdk/gdk.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <unistd.h>

struct BlinkSound {
    ca_context *ctx;
};

bool blink_sound_file_is_usable(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (!g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        return false;
    }
    return g_access(path, R_OK) == 0;
}

BlinkSoundResult blink_sound_play_with_backend(
    const char *custom_path,
    const BlinkSoundBackend *backend,
    void *user_data) {
    if (backend == NULL) {
        return BLINK_SOUND_PLAYED_BEEP;
    }

    if (custom_path != NULL && custom_path[0] != '\0') {
        if (blink_sound_file_is_usable(custom_path)) {
            if (backend->play_file != NULL &&
                backend->play_file(custom_path, user_data)) {
                return BLINK_SOUND_PLAYED_CUSTOM;
            }
            g_warning("blink: failed to play custom sound '%s'; falling back "
                      "to default chime",
                      custom_path);
        } else {
            g_warning("blink: custom sound '%s' is missing or unreadable; "
                      "falling back to default chime",
                      custom_path);
        }
    }

    if (backend->play_event != NULL) {
        if (backend->play_event("complete", user_data)) {
            return BLINK_SOUND_PLAYED_DEFAULT_EVENT;
        }
        if (backend->play_event("bell", user_data)) {
            return BLINK_SOUND_PLAYED_FALLBACK_EVENT;
        }
    }

    if (backend->beep != NULL) {
        backend->beep(user_data);
    }
    return BLINK_SOUND_PLAYED_BEEP;
}

static ca_context *ensure_canberra_ctx(BlinkSound *sound) {
    if (sound == NULL) {
        return NULL;
    }
    if (sound->ctx == NULL) {
        if (ca_context_create(&sound->ctx) == CA_SUCCESS) {
            (void)ca_context_change_props(sound->ctx,
                                          CA_PROP_APPLICATION_NAME, "Blink",
                                          NULL);
        } else {
            sound->ctx = NULL;
        }
    }
    return sound->ctx;
}

static bool canberra_play_file(const char *path, void *user_data) {
    BlinkSound *sound = user_data;
    ca_context *ctx = ensure_canberra_ctx(sound);
    if (ctx == NULL) {
        return false;
    }
    int rc = ca_context_play(ctx, 0, CA_PROP_MEDIA_FILENAME, path,
                             CA_PROP_EVENT_DESCRIPTION, "Eye break started",
                             NULL);
    return rc == CA_SUCCESS;
}

static bool canberra_play_event(const char *event_id, void *user_data) {
    BlinkSound *sound = user_data;
    ca_context *ctx = ensure_canberra_ctx(sound);
    if (ctx == NULL) {
        return false;
    }
    int rc = ca_context_play(ctx, 0, CA_PROP_EVENT_ID, event_id,
                             CA_PROP_EVENT_DESCRIPTION, "Eye break started",
                             NULL);
    return rc == CA_SUCCESS;
}

static void gdk_beep_fallback(void *user_data) {
    (void)user_data;
    GdkDisplay *display = gdk_display_get_default();
    if (display != NULL) {
        gdk_display_beep(display);
    }
}

BlinkSound *blink_sound_new(void) {
    BlinkSound *sound = calloc(1, sizeof(*sound));
    return sound;
}

void blink_sound_free(BlinkSound *sound) {
    if (sound == NULL) {
        return;
    }
    if (sound->ctx != NULL) {
        ca_context_destroy(sound->ctx);
        sound->ctx = NULL;
    }
    free(sound);
}

BlinkSoundResult blink_sound_play(BlinkSound *sound, const char *custom_path) {
    const BlinkSoundBackend backend = {
        .play_file = canberra_play_file,
        .play_event = canberra_play_event,
        .beep = gdk_beep_fallback,
    };
    return blink_sound_play_with_backend(custom_path, &backend, sound);
}

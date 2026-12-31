#ifndef BLINK_SOUND_H
#define BLINK_SOUND_H

#include <stdbool.h>

typedef struct BlinkSound BlinkSound;

typedef enum {
    BLINK_SOUND_PLAYED_CUSTOM = 0,
    BLINK_SOUND_PLAYED_DEFAULT_EVENT,
    BLINK_SOUND_PLAYED_FALLBACK_EVENT,
    BLINK_SOUND_PLAYED_BEEP,
} BlinkSoundResult;

typedef struct {
    bool (*play_file)(const char *path, void *user_data);
    bool (*play_event)(const char *event_id, void *user_data);
    void (*beep)(void *user_data);
} BlinkSoundBackend;

bool blink_sound_file_is_usable(const char *path);

BlinkSoundResult blink_sound_play_with_backend(
    const char *custom_path,
    const BlinkSoundBackend *backend,
    void *user_data);

BlinkSound *blink_sound_new(void);
void blink_sound_free(BlinkSound *sound);
BlinkSoundResult blink_sound_play(BlinkSound *sound, const char *custom_path);

#endif /* BLINK_SOUND_H */

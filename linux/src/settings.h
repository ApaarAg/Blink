#ifndef BLINK_SETTINGS_H
#define BLINK_SETTINGS_H

#include "config.h"

typedef struct BlinkSettings BlinkSettings;

typedef struct {
    void (*on_save)(const BlinkConfig *config, void *user_data);
    void (*on_water_goal)(int goal_ml, void *user_data);
    void (*on_test_sound)(const char *sound_path, void *user_data);
    void *user_data;
} BlinkSettingsCallbacks;

BlinkSettings *blink_settings_new(const BlinkSettingsCallbacks *callbacks);
void blink_settings_set_water_goal(BlinkSettings *settings, int goal_ml);
void blink_settings_show(BlinkSettings *settings, const BlinkConfig *current);
void blink_settings_free(BlinkSettings *settings);

#endif /* BLINK_SETTINGS_H */

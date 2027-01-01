#include "idle_state.h"

#include <stddef.h>

void blink_idle_state_init(BlinkIdleState *state) {
    if (state == NULL) {
        return;
    }
    state->mechanism = BLINK_IDLE_MECHANISM_NONE;
    state->ext_idled = false;
    state->ext_idle_since_ms = 0;
    state->has_sample = false;
    state->sample_idle_ms = 0;
    state->sample_at_ms = 0;
}

const char *blink_idle_mechanism_name(BlinkIdleMechanism mechanism) {
    switch (mechanism) {
    case BLINK_IDLE_MECHANISM_XSCREENSAVER:
        return "XScreenSaver";
    case BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY:
        return "ext-idle-notify-v1";
    case BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR:
        return "org.gnome.Mutter.IdleMonitor";
    case BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER:
        return "org.freedesktop.ScreenSaver";
    case BLINK_IDLE_MECHANISM_NONE:
    default:
        return "unavailable";
    }
}

void blink_idle_state_ext_idled(BlinkIdleState *state, int64_t now_ms,
                                int64_t timeout_ms) {
    if (state == NULL || timeout_ms < 0) {
        return;
    }
    state->mechanism = BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY;
    if (state->ext_idled) {
        return;
    }
    state->ext_idled = true;
    state->ext_idle_since_ms = now_ms - timeout_ms;
}

void blink_idle_state_ext_resumed(BlinkIdleState *state) {
    if (state == NULL) {
        return;
    }
    state->ext_idled = false;
    state->ext_idle_since_ms = 0;
}

bool blink_idle_state_ext_idle_ms(const BlinkIdleState *state, int64_t now_ms,
                                  int64_t *out_idle_ms) {
    if (state == NULL || out_idle_ms == NULL ||
        state->mechanism != BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY) {
        return false;
    }
    if (!state->ext_idled) {
        *out_idle_ms = 0;
        return true;
    }
    int64_t idle_ms = now_ms - state->ext_idle_since_ms;
    *out_idle_ms = idle_ms > 0 ? idle_ms : 0;
    return true;
}

bool blink_idle_state_record_sample(BlinkIdleState *state,
                                    BlinkIdleMechanism mechanism,
                                    int64_t idle_ms, int64_t now_ms) {
    if (state == NULL || idle_ms < 0 ||
        (mechanism != BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR &&
         mechanism != BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER)) {
        return false;
    }
    state->mechanism = mechanism;
    state->has_sample = true;
    state->sample_idle_ms = idle_ms;
    state->sample_at_ms = now_ms;
    return true;
}

bool blink_idle_state_sample_idle_ms(const BlinkIdleState *state,
                                     int64_t now_ms, int64_t max_age_ms,
                                     int64_t *out_idle_ms) {
    if (state == NULL || out_idle_ms == NULL || !state->has_sample ||
        max_age_ms < 0) {
        return false;
    }
    int64_t age_ms = now_ms - state->sample_at_ms;
    if (age_ms < 0 || age_ms > max_age_ms) {
        return false;
    }
    *out_idle_ms = state->sample_idle_ms + age_ms;
    return true;
}

void blink_idle_state_clear(BlinkIdleState *state) {
    blink_idle_state_init(state);
}

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* How Blink learned the current idle time. The order in activity.c is
 * ext-idle-notify-v1 first on Wayland, then a session D-Bus service, and
 * XScreenSaver on X11. NONE means no source has answered yet, so callers
 * must not guess an idle time. */
typedef enum {
    BLINK_IDLE_MECHANISM_NONE = 0,
    BLINK_IDLE_MECHANISM_XSCREENSAVER,
    BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY,
    BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR,
    BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER
} BlinkIdleMechanism;

/* Pure idle bookkeeping, kept apart from Wayland, D-Bus and X11 so the
 * arithmetic can be unit tested without a compositor. All times are
 * monotonic milliseconds supplied by the caller. */
typedef struct {
    BlinkIdleMechanism mechanism;
    /* ext-idle-notify-v1: set while the seat is reported idle. */
    bool ext_idled;
    int64_t ext_idle_since_ms;
    /* D-Bus fallback: last sampled idle time and when it was sampled. */
    bool has_sample;
    int64_t sample_idle_ms;
    int64_t sample_at_ms;
} BlinkIdleState;

void blink_idle_state_init(BlinkIdleState *state);
const char *blink_idle_mechanism_name(BlinkIdleMechanism mechanism);

/* Record an ext-idle-notify-v1 idled event received at now_ms for a
 * notification created with timeout_ms. The seat has therefore been idle
 * since now_ms - timeout_ms. Duplicate idled events keep the first
 * timestamp. */
void blink_idle_state_ext_idled(BlinkIdleState *state, int64_t now_ms,
                                int64_t timeout_ms);
void blink_idle_state_ext_resumed(BlinkIdleState *state);

/* Idle time from the ext-idle-notify-v1 state. Returns false when that
 * mechanism is not the active one. While the seat is not idled the idle
 * time is below the notification timeout, reported as 0 so the timer
 * treats the user as active. */
bool blink_idle_state_ext_idle_ms(const BlinkIdleState *state, int64_t now_ms,
                                  int64_t *out_idle_ms);

/* Record a D-Bus idle sample. Negative samples are rejected. */
bool blink_idle_state_record_sample(BlinkIdleState *state,
                                    BlinkIdleMechanism mechanism,
                                    int64_t idle_ms, int64_t now_ms);

/* Idle time from the last D-Bus sample, extrapolated by the time since
 * the sample. Returns false when there is no sample or it is older than
 * max_age_ms, so a dead service cannot keep the user idle forever. */
bool blink_idle_state_sample_idle_ms(const BlinkIdleState *state,
                                     int64_t now_ms, int64_t max_age_ms,
                                     int64_t *out_idle_ms);

/* Forget the active mechanism and any sample, for example after the
 * compositor or D-Bus service went away. */
void blink_idle_state_clear(BlinkIdleState *state);

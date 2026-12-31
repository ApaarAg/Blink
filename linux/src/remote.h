#ifndef BLINK_REMOTE_H
#define BLINK_REMOTE_H

#include "timer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Longest timed pause accepted by `blink --pause MINUTES` (24 hours). */
#define BLINK_REMOTE_MAX_PAUSE_MINUTES 1440

typedef enum {
    BLINK_REMOTE_NONE = 0,
    BLINK_REMOTE_STATUS,
    BLINK_REMOTE_PAUSE,
    BLINK_REMOTE_RESUME,
    BLINK_REMOTE_BREAK_NOW,
} BlinkRemoteAction;

/* Raw command-line flags, before validation. */
typedef struct {
    bool status;
    bool pause;
    const char *pause_minutes; /* NULL when --pause has no value. */
    bool resume;
    bool break_now;
} BlinkRemoteFlags;

typedef struct {
    BlinkRemoteAction action;
    int64_t pause_seconds; /* 0 pauses until resumed. */
} BlinkRemoteCommand;

/* Turns flags into one command. Returns false and sets *error to a static
 * message when the flags conflict or MINUTES is not valid. */
bool blink_remote_command_from_flags(const BlinkRemoteFlags *flags,
                                     BlinkRemoteCommand *out,
                                     const char **error);

/* Applies a command to the timer and returns the resulting timer event. */
BlinkTimerEvent blink_remote_apply(const BlinkRemoteCommand *command,
                                   BlinkTimer *timer,
                                   int64_t now_ms);

/* Writes a one-line status such as "work 14:32" or "paused". */
void blink_remote_format_status(const BlinkTimer *timer,
                                int64_t now_ms,
                                char *buf,
                                size_t buf_size);

#endif /* BLINK_REMOTE_H */

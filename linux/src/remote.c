#include "remote.h"

#include <stdio.h>

static bool parse_minutes(const char *text, int64_t *out) {
    if (text == NULL || text[0] == '\0') {
        return false;
    }

    int64_t minutes = 0;
    for (const char *p = text; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return false;
        }
        minutes = minutes * 10 + (*p - '0');
        if (minutes > BLINK_REMOTE_MAX_PAUSE_MINUTES) {
            return false;
        }
    }
    if (minutes < 1) {
        return false;
    }

    *out = minutes;
    return true;
}

bool blink_remote_command_from_flags(const BlinkRemoteFlags *flags,
                                     BlinkRemoteCommand *out,
                                     const char **error) {
    if (flags == NULL || out == NULL) {
        return false;
    }

    *out = (BlinkRemoteCommand){.action = BLINK_REMOTE_NONE};

    int count = (flags->status ? 1 : 0) + (flags->pause ? 1 : 0) +
                (flags->resume ? 1 : 0) + (flags->break_now ? 1 : 0);
    if (count > 1) {
        if (error != NULL) {
            *error = "use only one of --status, --pause, --resume and "
                     "--break-now at a time";
        }
        return false;
    }

    if (flags->status) {
        out->action = BLINK_REMOTE_STATUS;
    } else if (flags->pause) {
        if (flags->pause_minutes != NULL) {
            int64_t minutes = 0;
            if (!parse_minutes(flags->pause_minutes, &minutes)) {
                if (error != NULL) {
                    *error = "--pause takes a whole number of minutes from 1 "
                             "to 1440";
                }
                return false;
            }
            out->pause_seconds = minutes * 60;
        }
        out->action = BLINK_REMOTE_PAUSE;
    } else if (flags->resume) {
        out->action = BLINK_REMOTE_RESUME;
    } else if (flags->break_now) {
        out->action = BLINK_REMOTE_BREAK_NOW;
    }
    return true;
}

BlinkTimerEvent blink_remote_apply(const BlinkRemoteCommand *command,
                                   BlinkTimer *timer,
                                   int64_t now_ms) {
    if (command == NULL || timer == NULL) {
        return BLINK_TIMER_EVENT_NONE;
    }

    switch (command->action) {
    case BLINK_REMOTE_PAUSE:
        return command->pause_seconds > 0
                   ? blink_timer_pause_for(timer, command->pause_seconds * 1000,
                                           now_ms)
                   : blink_timer_pause(timer, now_ms);
    case BLINK_REMOTE_RESUME:
        return blink_timer_resume(timer, now_ms);
    case BLINK_REMOTE_BREAK_NOW:
        return blink_timer_break_now(timer, now_ms);
    case BLINK_REMOTE_STATUS:
    case BLINK_REMOTE_NONE:
    default:
        return BLINK_TIMER_EVENT_NONE;
    }
}

void blink_remote_format_status(const BlinkTimer *timer,
                                int64_t now_ms,
                                char *buf,
                                size_t buf_size) {
    if (buf == NULL || buf_size == 0) {
        return;
    }

    char time_buf[24];
    blink_timer_format_remaining(blink_timer_remaining_seconds(timer, now_ms),
                                 time_buf, sizeof(time_buf));

    switch (blink_timer_state(timer)) {
    case BLINK_TIMER_BREAK:
        snprintf(buf, buf_size, "break %s", time_buf);
        return;
    case BLINK_TIMER_PAUSED:
        if (blink_timer_is_locked(timer)) {
            snprintf(buf, buf_size, "locked");
        } else if (blink_timer_is_manually_paused(timer)) {
            int64_t pause_s = blink_timer_pause_remaining_seconds(timer, now_ms);
            if (pause_s > 0) {
                blink_timer_format_remaining(pause_s, time_buf,
                                             sizeof(time_buf));
                snprintf(buf, buf_size, "paused %s", time_buf);
            } else {
                snprintf(buf, buf_size, "paused");
            }
        } else {
            snprintf(buf, buf_size, "idle");
        }
        return;
    case BLINK_TIMER_SNOOZED:
    case BLINK_TIMER_WORK:
    default:
        if (blink_timer_is_break_deferred(timer)) {
            snprintf(buf, buf_size, "delayed");
        } else {
            snprintf(buf, buf_size, "%s %s",
                     blink_timer_state(timer) == BLINK_TIMER_SNOOZED ? "snoozed"
                                                                     : "work",
                     time_buf);
        }
        return;
    }
}

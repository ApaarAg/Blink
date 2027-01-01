#include "focus_session.h"

#include <limits.h>
#include <stddef.h>

static int64_t effective_now(const BlinkFocusSession *session, int64_t now_ms) {
    return now_ms < session->last_now_ms ? session->last_now_ms : now_ms;
}

static int64_t add_duration(int64_t now_ms, int64_t duration_ms) {
    return now_ms > INT64_MAX - duration_ms ? INT64_MAX
                                            : now_ms + duration_ms;
}

bool blink_focus_session_start(BlinkFocusSession *session,
                               int64_t duration_seconds,
                               int64_t restorative_break_seconds,
                               int64_t now_ms) {
    if (session == NULL || duration_seconds <= 0 ||
        duration_seconds > INT64_MAX / 1000 ||
        restorative_break_seconds <= 0 ||
        restorative_break_seconds > INT64_MAX / 1000) {
        return false;
    }

    session->duration_ms = duration_seconds * 1000;
    session->restorative_break_seconds = restorative_break_seconds;
    session->remaining_ms = session->duration_ms;
    session->last_now_ms = now_ms;
    session->deadline_ms = add_duration(now_ms, session->duration_ms);
    session->state = BLINK_FOCUS_RUNNING;
    return true;
}

BlinkFocusEvent blink_focus_session_tick(BlinkFocusSession *session,
                                         int64_t now_ms) {
    if (session == NULL || session->state != BLINK_FOCUS_RUNNING) {
        return BLINK_FOCUS_EVENT_NONE;
    }

    int64_t now = effective_now(session, now_ms);
    session->last_now_ms = now;
    if (now < session->deadline_ms) {
        return BLINK_FOCUS_EVENT_NONE;
    }

    session->state = BLINK_FOCUS_STOPPED;
    session->remaining_ms = 0;
    session->deadline_ms = 0;
    return BLINK_FOCUS_EVENT_COMPLETED;
}

bool blink_focus_session_pause(BlinkFocusSession *session, int64_t now_ms) {
    if (session == NULL || session->state != BLINK_FOCUS_RUNNING) {
        return false;
    }

    int64_t now = effective_now(session, now_ms);
    if (now >= session->deadline_ms) {
        return false;
    }
    session->remaining_ms = session->deadline_ms > now
                                ? session->deadline_ms - now
                                : 0;
    session->last_now_ms = now;
    session->deadline_ms = 0;
    session->state = BLINK_FOCUS_PAUSED;
    return true;
}

bool blink_focus_session_resume(BlinkFocusSession *session, int64_t now_ms) {
    if (session == NULL || session->state != BLINK_FOCUS_PAUSED) {
        return false;
    }

    int64_t now = effective_now(session, now_ms);
    session->last_now_ms = now;
    session->deadline_ms = add_duration(now, session->remaining_ms);
    session->state = BLINK_FOCUS_RUNNING;
    return true;
}

bool blink_focus_session_stop(BlinkFocusSession *session) {
    if (session == NULL || session->state == BLINK_FOCUS_STOPPED) {
        return false;
    }

    session->state = BLINK_FOCUS_STOPPED;
    session->remaining_ms = 0;
    session->deadline_ms = 0;
    return true;
}

BlinkFocusState blink_focus_session_state(const BlinkFocusSession *session) {
    return session == NULL ? BLINK_FOCUS_STOPPED : session->state;
}

int64_t blink_focus_session_remaining_ms(const BlinkFocusSession *session,
                                         int64_t now_ms) {
    if (session == NULL || session->state == BLINK_FOCUS_STOPPED) {
        return 0;
    }
    if (session->state == BLINK_FOCUS_PAUSED) {
        return session->remaining_ms;
    }

    int64_t now = effective_now(session, now_ms);
    return session->deadline_ms > now ? session->deadline_ms - now : 0;
}

int64_t blink_focus_session_remaining_seconds(const BlinkFocusSession *session,
                                              int64_t now_ms) {
    int64_t remaining_ms = blink_focus_session_remaining_ms(session, now_ms);
    return remaining_ms > 0 ? 1 + (remaining_ms - 1) / 1000 : 0;
}

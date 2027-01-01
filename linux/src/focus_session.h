#ifndef BLINK_FOCUS_SESSION_H
#define BLINK_FOCUS_SESSION_H

#include <stdbool.h>
#include <stdint.h>

#define BLINK_FOCUS_POMODORO_WORK_SECONDS (25 * 60)
#define BLINK_FOCUS_POMODORO_BREAK_SECONDS (5 * 60)
#define BLINK_FOCUS_DEEP_WORK_SECONDS (50 * 60)
#define BLINK_FOCUS_DEEP_WORK_BREAK_SECONDS (10 * 60)

typedef enum {
    BLINK_FOCUS_STOPPED = 0,
    BLINK_FOCUS_RUNNING,
    BLINK_FOCUS_PAUSED,
} BlinkFocusState;

typedef enum {
    BLINK_FOCUS_EVENT_NONE = 0,
    BLINK_FOCUS_EVENT_COMPLETED,
} BlinkFocusEvent;

typedef struct {
    BlinkFocusState state;
    int64_t duration_ms;
    int64_t restorative_break_seconds;
    int64_t deadline_ms;
    int64_t remaining_ms;
    int64_t last_now_ms;
} BlinkFocusSession;

bool blink_focus_session_start(BlinkFocusSession *session,
                               int64_t duration_seconds,
                               int64_t restorative_break_seconds,
                               int64_t now_ms);
BlinkFocusEvent blink_focus_session_tick(BlinkFocusSession *session,
                                         int64_t now_ms);
bool blink_focus_session_pause(BlinkFocusSession *session, int64_t now_ms);
bool blink_focus_session_resume(BlinkFocusSession *session, int64_t now_ms);
bool blink_focus_session_stop(BlinkFocusSession *session);
BlinkFocusState blink_focus_session_state(const BlinkFocusSession *session);
int64_t blink_focus_session_remaining_ms(const BlinkFocusSession *session,
                                         int64_t now_ms);
int64_t blink_focus_session_remaining_seconds(const BlinkFocusSession *session,
                                              int64_t now_ms);

#endif

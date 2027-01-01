#include "focus_session.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr)                                                            \
    do {                                                                       \
        if (!(expr)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);    \
            exit(1);                                                           \
        }                                                                      \
    } while (0)

static void test_start_countdown_and_completion(void) {
    BlinkFocusSession session = {0};
    CHECK(!blink_focus_session_start(NULL, 25 * 60, 5 * 60, 0));
    CHECK(!blink_focus_session_start(&session, 0, 5 * 60, 0));
    CHECK(!blink_focus_session_start(&session, 25 * 60, 0, 0));
    CHECK(!blink_focus_session_start(&session, INT64_MAX / 1000 + 1,
                                     5 * 60, 0));
    CHECK(blink_focus_session_start(&session, BLINK_FOCUS_POMODORO_WORK_SECONDS,
                                    BLINK_FOCUS_POMODORO_BREAK_SECONDS, 1000));
    CHECK(session.restorative_break_seconds ==
          BLINK_FOCUS_POMODORO_BREAK_SECONDS);
    CHECK(blink_focus_session_state(&session) == BLINK_FOCUS_RUNNING);
    CHECK(blink_focus_session_remaining_seconds(&session, 1000) == 1500);
    CHECK(blink_focus_session_tick(&session, 1500999) ==
          BLINK_FOCUS_EVENT_NONE);
    CHECK(blink_focus_session_remaining_ms(&session, 1500999) == 1);
    CHECK(blink_focus_session_tick(&session, 1501000) ==
          BLINK_FOCUS_EVENT_COMPLETED);
    CHECK(blink_focus_session_state(&session) == BLINK_FOCUS_STOPPED);
    CHECK(blink_focus_session_remaining_ms(&session, 1501000) == 0);
    CHECK(blink_focus_session_tick(&session, 1502000) ==
          BLINK_FOCUS_EVENT_NONE);
}

static void test_pause_resume_preserves_remaining_time(void) {
    BlinkFocusSession session = {0};
    CHECK(!blink_focus_session_pause(&session, 500));
    CHECK(blink_focus_session_start(&session, BLINK_FOCUS_DEEP_WORK_SECONDS,
                                    BLINK_FOCUS_DEEP_WORK_BREAK_SECONDS, 500));
    CHECK(session.restorative_break_seconds ==
          BLINK_FOCUS_DEEP_WORK_BREAK_SECONDS);
    CHECK(blink_focus_session_pause(&session, 600500));
    CHECK(blink_focus_session_state(&session) == BLINK_FOCUS_PAUSED);
    CHECK(blink_focus_session_remaining_ms(&session, 9000000) == 2400000);
    CHECK(blink_focus_session_tick(&session, 9000000) ==
          BLINK_FOCUS_EVENT_NONE);

    CHECK(blink_focus_session_resume(&session, 9000000));
    CHECK(blink_focus_session_state(&session) == BLINK_FOCUS_RUNNING);
    CHECK(blink_focus_session_remaining_ms(&session, 9000000) == 2400000);
    CHECK(blink_focus_session_tick(&session, 11399999) ==
          BLINK_FOCUS_EVENT_NONE);
    CHECK(blink_focus_session_tick(&session, 11400000) ==
          BLINK_FOCUS_EVENT_COMPLETED);
}

static void test_early_stop_and_monotonic_guard(void) {
    BlinkFocusSession session = {0};
    CHECK(blink_focus_session_start(&session, 300, 5 * 60, 10000));
    CHECK(blink_focus_session_remaining_ms(&session, 20000) == 290000);
    CHECK(blink_focus_session_tick(&session, 20000) == BLINK_FOCUS_EVENT_NONE);
    CHECK(blink_focus_session_remaining_ms(&session, 9000) == 290000);
    CHECK(blink_focus_session_stop(&session));
    CHECK(!blink_focus_session_stop(&session));
    CHECK(blink_focus_session_remaining_ms(&session, 20000) == 0);
}

static void test_pause_at_deadline_does_not_freeze_session(void) {
    BlinkFocusSession session = {0};
    CHECK(blink_focus_session_start(&session, 1, 1, 1000));
    CHECK(!blink_focus_session_pause(&session, 2000));
    CHECK(blink_focus_session_tick(&session, 2000) ==
          BLINK_FOCUS_EVENT_COMPLETED);
}

int main(void) {
    test_start_countdown_and_completion();
    test_pause_resume_preserves_remaining_time();
    test_early_stop_and_monotonic_guard();
    test_pause_at_deadline_does_not_freeze_session();
    puts("focus session tests passed");
    return 0;
}

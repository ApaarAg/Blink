#include "remote.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                            \
    do {                                                                       \
        if (!(expr)) {                                                         \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, \
                    #expr);                                                    \
            exit(1);                                                           \
        }                                                                      \
    } while (0)

static bool parse_pause(const char *minutes, BlinkRemoteCommand *out) {
    const char *error = NULL;
    BlinkRemoteFlags flags = {.pause = true, .pause_minutes = minutes};
    bool ok = blink_remote_command_from_flags(&flags, out, &error);
    CHECK(ok == (error == NULL));
    return ok;
}

static void test_flags(void) {
    BlinkRemoteCommand cmd;
    const char *error = NULL;

    BlinkRemoteFlags none = {0};
    CHECK(blink_remote_command_from_flags(&none, &cmd, &error));
    CHECK(cmd.action == BLINK_REMOTE_NONE);

    BlinkRemoteFlags status = {.status = true};
    CHECK(blink_remote_command_from_flags(&status, &cmd, &error));
    CHECK(cmd.action == BLINK_REMOTE_STATUS);

    BlinkRemoteFlags resume = {.resume = true};
    CHECK(blink_remote_command_from_flags(&resume, &cmd, &error));
    CHECK(cmd.action == BLINK_REMOTE_RESUME);

    BlinkRemoteFlags break_now = {.break_now = true};
    CHECK(blink_remote_command_from_flags(&break_now, &cmd, &error));
    CHECK(cmd.action == BLINK_REMOTE_BREAK_NOW);
    CHECK(error == NULL);

    BlinkRemoteFlags both = {.pause = true, .resume = true};
    CHECK(!blink_remote_command_from_flags(&both, &cmd, &error));
    CHECK(cmd.action == BLINK_REMOTE_NONE);
    CHECK(error != NULL);

    CHECK(!blink_remote_command_from_flags(NULL, &cmd, NULL));
    CHECK(!blink_remote_command_from_flags(&none, NULL, NULL));
    CHECK(!blink_remote_command_from_flags(&both, &cmd, NULL));
}

static void test_pause_minutes(void) {
    BlinkRemoteCommand cmd;

    CHECK(parse_pause(NULL, &cmd));
    CHECK(cmd.action == BLINK_REMOTE_PAUSE);
    CHECK(cmd.pause_seconds == 0);

    CHECK(parse_pause("1", &cmd));
    CHECK(cmd.pause_seconds == 60);
    CHECK(parse_pause("45", &cmd));
    CHECK(cmd.pause_seconds == 2700);
    CHECK(parse_pause("1440", &cmd));
    CHECK(cmd.pause_seconds == 86400);

    static const char *const bad[] = {
        "", "0", "-5", "+5", "1441", "1.5", "10m", " 10", "abc",
        "99999999999999999999999999",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(!parse_pause(bad[i], &cmd));
        CHECK(cmd.action == BLINK_REMOTE_NONE);
    }
}

static void check_status(const BlinkTimer *timer,
                         int64_t now_ms,
                         const char *expected) {
    char buf[64];
    blink_remote_format_status(timer, now_ms, buf, sizeof(buf));
    if (strcmp(buf, expected) != 0) {
        fprintf(stderr, "status: expected '%s', got '%s'\n", expected, buf);
        exit(1);
    }
}

static void test_apply_and_status(void) {
    BlinkTimer timer;
    CHECK(blink_timer_init(&timer, NULL, 0));
    check_status(&timer, 0, "work 20:00");
    check_status(&timer, 328000, "work 14:32");

    BlinkRemoteCommand status = {.action = BLINK_REMOTE_STATUS};
    CHECK(blink_remote_apply(&status, &timer, 328000) ==
          BLINK_TIMER_EVENT_NONE);
    check_status(&timer, 328000, "work 14:32");

    BlinkRemoteCommand timed = {.action = BLINK_REMOTE_PAUSE,
                                .pause_seconds = 1800};
    CHECK(blink_remote_apply(&timed, &timer, 328000) ==
          BLINK_TIMER_EVENT_PAUSED);
    check_status(&timer, 329000, "paused 29:59");

    /* A plain --pause replaces a timed pause with an indefinite one. */
    BlinkRemoteCommand pause = {.action = BLINK_REMOTE_PAUSE};
    CHECK(blink_remote_apply(&pause, &timer, 330000) ==
          BLINK_TIMER_EVENT_PAUSED);
    check_status(&timer, 330000, "paused");
    CHECK(blink_remote_apply(&pause, &timer, 331000) ==
          BLINK_TIMER_EVENT_NONE);

    BlinkRemoteCommand resume = {.action = BLINK_REMOTE_RESUME};
    CHECK(blink_remote_apply(&resume, &timer, 340000) ==
          BLINK_TIMER_EVENT_RESUMED);
    check_status(&timer, 340000, "work 14:32");
    CHECK(blink_remote_apply(&resume, &timer, 340000) ==
          BLINK_TIMER_EVENT_NONE);

    BlinkRemoteCommand break_now = {.action = BLINK_REMOTE_BREAK_NOW};
    CHECK(blink_remote_apply(&break_now, &timer, 340000) ==
          BLINK_TIMER_EVENT_BREAK_STARTED);
    check_status(&timer, 345000, "break 00:15");
    CHECK(blink_remote_apply(&break_now, &timer, 345000) ==
          BLINK_TIMER_EVENT_NONE);

    CHECK(blink_timer_snooze(&timer, 345000) ==
          BLINK_TIMER_EVENT_BREAK_SNOOZED);
    check_status(&timer, 345000, "snoozed 05:00");

    CHECK(blink_remote_apply(NULL, &timer, 0) == BLINK_TIMER_EVENT_NONE);
    CHECK(blink_remote_apply(&pause, NULL, 0) == BLINK_TIMER_EVENT_NONE);
    blink_remote_format_status(&timer, 0, NULL, 0);
}

static void test_automatic_pause_status(void) {
    BlinkTimer timer;
    CHECK(blink_timer_init(&timer, NULL, 0));
    (void)blink_timer_update_idle(&timer, 120000, 120000);
    check_status(&timer, 120000, "idle");

    CHECK(blink_timer_init(&timer, NULL, 0));
    (void)blink_timer_set_locked(&timer, true, 1000, 1000);
    check_status(&timer, 1000, "locked");

    CHECK(blink_timer_init(&timer, NULL, 0));
    (void)blink_timer_set_fullscreen(&timer, true, 1000);
    (void)blink_timer_tick(&timer, 1200000);
    check_status(&timer, 1200000, "delayed");
}

int main(void) {
    test_flags();
    test_pause_minutes();
    test_apply_and_status();
    test_automatic_pause_status();
    printf("All remote tests passed.\n");
    return 0;
}

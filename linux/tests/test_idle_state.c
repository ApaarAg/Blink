#include "idle_state.h"

#include <glib.h>
#include <string.h>

static void test_mechanism_names(void) {
    g_assert_cmpstr(blink_idle_mechanism_name(BLINK_IDLE_MECHANISM_NONE), ==,
                    "unavailable");
    g_assert_cmpstr(
        blink_idle_mechanism_name(BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY), ==,
        "ext-idle-notify-v1");
    g_assert_cmpstr(
        blink_idle_mechanism_name(BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR),
        ==, "org.gnome.Mutter.IdleMonitor");
    g_assert_cmpstr(blink_idle_mechanism_name(
                        BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER),
                    ==, "org.freedesktop.ScreenSaver");
    g_assert_cmpstr(
        blink_idle_mechanism_name(BLINK_IDLE_MECHANISM_XSCREENSAVER), ==,
        "XScreenSaver");
}

static void test_ext_idle_lifecycle(void) {
    BlinkIdleState state;
    blink_idle_state_init(&state);
    int64_t idle_ms = -1;

    /* No mechanism yet: callers must not guess. */
    g_assert_false(blink_idle_state_ext_idle_ms(&state, 10000, &idle_ms));

    /* Idled at t=10000 with a 1000 ms timeout means idle since t=9000. */
    blink_idle_state_ext_idled(&state, 10000, 1000);
    g_assert_true(blink_idle_state_ext_idle_ms(&state, 10000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 1000);
    g_assert_true(blink_idle_state_ext_idle_ms(&state, 130000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 121000);

    /* A duplicate idled event keeps the original start. */
    blink_idle_state_ext_idled(&state, 200000, 1000);
    g_assert_true(blink_idle_state_ext_idle_ms(&state, 200000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 191000);

    /* Resumed means active again, and a later idled starts fresh. */
    blink_idle_state_ext_resumed(&state);
    g_assert_true(blink_idle_state_ext_idle_ms(&state, 200500, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 0);
    blink_idle_state_ext_idled(&state, 210000, 1000);
    g_assert_true(blink_idle_state_ext_idle_ms(&state, 210000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 1000);
}

static void test_dbus_sample_extrapolation_and_expiry(void) {
    BlinkIdleState state;
    blink_idle_state_init(&state);
    int64_t idle_ms = -1;

    g_assert_false(
        blink_idle_state_sample_idle_ms(&state, 5000, 15000, &idle_ms));
    g_assert_false(blink_idle_state_record_sample(
        &state, BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR, -1, 5000));
    g_assert_false(blink_idle_state_record_sample(
        &state, BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY, 100, 5000));

    g_assert_true(blink_idle_state_record_sample(
        &state, BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER, 60000, 5000));
    g_assert_cmpint(state.mechanism, ==,
                    BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER);
    g_assert_true(
        blink_idle_state_sample_idle_ms(&state, 5000, 15000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 60000);
    g_assert_true(
        blink_idle_state_sample_idle_ms(&state, 12000, 15000, &idle_ms));
    g_assert_cmpint(idle_ms, ==, 67000);

    /* A stale sample from a dead service must stop being reported. */
    g_assert_false(
        blink_idle_state_sample_idle_ms(&state, 20001, 15000, &idle_ms));
    /* Clock going backwards is rejected rather than extrapolated. */
    g_assert_false(
        blink_idle_state_sample_idle_ms(&state, 4000, 15000, &idle_ms));

    blink_idle_state_clear(&state);
    g_assert_cmpint(state.mechanism, ==, BLINK_IDLE_MECHANISM_NONE);
    g_assert_false(
        blink_idle_state_sample_idle_ms(&state, 5000, 15000, &idle_ms));
}

int main(void) {
    test_mechanism_names();
    test_ext_idle_lifecycle();
    test_dbus_sample_extrapolation_and_expiry();
    return 0;
}

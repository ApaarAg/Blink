#include "activity.h"

#include "display_backend.h"
#include "idle_state.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/scrnsaver.h>
#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef HAVE_EXT_IDLE_NOTIFY
#include <wayland-client.h>

#include "ext-idle-notify-v1-client-protocol.h"
#endif

/* The compositor reports idled once the seat has been inactive for this
 * long, so idle time is derived from that moment. One second keeps the
 * derived value close to the real idle time without busy polling. */
#define BLINK_EXT_IDLE_TIMEOUT_MS 1000
/* Refresh a D-Bus idle sample at most this often, and never trust one
 * older than the max age, so a dead service cannot pin the user idle. */
#define BLINK_DBUS_IDLE_REFRESH_MS 2000
#define BLINK_DBUS_IDLE_MAX_AGE_MS 15000
#define BLINK_DBUS_IDLE_RETRY_MS 60000

typedef struct {
    BlinkIdleMechanism mechanism;
    const char *bus_name;
    const char *object_path;
    const char *interface_name;
    const char *method_name;
    const char *reply_type;
    bool reply_is_seconds;
} BlinkDbusIdleCandidate;

/* GNOME first: Mutter reports exact milliseconds and GNOME compositors
 * may not offer ext-idle-notify-v1 or layer shell. The freedesktop
 * ScreenSaver service is the wider fallback and reports seconds. */
static const BlinkDbusIdleCandidate dbus_idle_candidates[] = {
    {BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR,
     "org.gnome.Mutter.IdleMonitor", "/org/gnome/Mutter/IdleMonitor/Core",
     "org.gnome.Mutter.IdleMonitor", "GetIdletime", "(t)",
     false},
    {BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER,
     "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
     "org.freedesktop.ScreenSaver", "GetSessionIdleTime",
     "(u)", true},
};
#define BLINK_DBUS_IDLE_CANDIDATE_COUNT \
    (sizeof(dbus_idle_candidates) / sizeof(dbus_idle_candidates[0]))

struct BlinkActivity {
    int ref_count;
    bool disposed;
    bool wayland;
    BlinkIdleState idle;

    /* X11 */
    Display *display;
    XScreenSaverInfo *ss_info;
    Atom atom_active_window;
    Atom atom_wm_state;
    Atom atom_wm_state_fullscreen;
    Atom atom_wm_pid;
    bool has_xss;

    /* Session D-Bus fallback, Wayland only */
    GDBusConnection *session_bus;
    GCancellable *dbus_cancellable;
    size_t dbus_candidate_index;
    bool dbus_in_flight;
    bool dbus_fallback_pending;
    bool dbus_has_failed;
    int64_t dbus_last_failure_ms;

#ifdef HAVE_EXT_IDLE_NOTIFY
    /* ext-idle-notify-v1, Wayland only */
    struct wl_display *wl_display;
    struct wl_registry *wl_registry;
    struct wl_seat *wl_seat;
    struct ext_idle_notifier_v1 *idle_notifier;
    struct ext_idle_notification_v1 *idle_notification;
    uint32_t wl_seat_name;
    uint32_t idle_notifier_name;
    GIOChannel *wl_channel;
    guint wl_watch_id;
    bool ext_failed;
#endif
};

static int64_t monotonic_ms(void) {
    return g_get_monotonic_time() / 1000;
}

static BlinkActivity *activity_ref(BlinkActivity *activity) {
    activity->ref_count++;
    return activity;
}

static void activity_destroy(BlinkActivity *activity);

static void activity_unref(BlinkActivity *activity) {
    if (--activity->ref_count == 0) {
        activity_destroy(activity);
    }
}

/* ------------------------------------------------------------------ */
/* Session D-Bus idle fallback                                         */
/* ------------------------------------------------------------------ */

static void dbus_idle_call_candidate(BlinkActivity *activity);

static void dbus_idle_failed(BlinkActivity *activity) {
    activity->dbus_in_flight = false;
    if (activity->disposed) {
        return;
    }
    /* A previously working service went away: stop trusting its sample
     * and move on to the next candidate. */
    if (activity->idle.mechanism ==
            BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR ||
        activity->idle.mechanism ==
            BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER) {
        blink_idle_state_clear(&activity->idle);
    }
    activity->dbus_candidate_index++;
    if (activity->dbus_candidate_index < BLINK_DBUS_IDLE_CANDIDATE_COUNT) {
        dbus_idle_call_candidate(activity);
        return;
    }
    activity->dbus_candidate_index = 0;
    activity->dbus_fallback_pending = false;
    activity->dbus_has_failed = true;
    activity->dbus_last_failure_ms = monotonic_ms();
    g_warning("idle detection unavailable: no ext-idle-notify-v1 and no "
              "session D-Bus idle service answered; idle based pausing "
              "is off");
}

static void on_dbus_idle_call_done(GObject *source, GAsyncResult *res,
                                   gpointer user_data) {
    BlinkActivity *activity = user_data;
    GError *error = NULL;
    GVariant *result = g_dbus_connection_call_finish(
        G_DBUS_CONNECTION(source), res, &error);

    if (result == NULL) {
        if (error != NULL) {
            g_error_free(error);
        }
        dbus_idle_failed(activity);
        activity_unref(activity);
        return;
    }

    const BlinkDbusIdleCandidate *candidate =
        &dbus_idle_candidates[activity->dbus_candidate_index];
    int64_t idle_ms = -1;
    if (candidate->reply_is_seconds) {
        guint32 seconds = 0;
        g_variant_get(result, "(u)", &seconds);
        idle_ms = (int64_t)seconds * 1000;
    } else {
        guint64 milliseconds = 0;
        g_variant_get(result, "(t)", &milliseconds);
        idle_ms = milliseconds > (guint64)INT64_MAX
                      ? INT64_MAX
                      : (int64_t)milliseconds;
    }
    g_variant_unref(result);
    activity->dbus_in_flight = false;

    if (!activity->disposed &&
        blink_idle_state_record_sample(&activity->idle, candidate->mechanism,
                                       idle_ms, monotonic_ms())) {
        if (activity->dbus_fallback_pending) {
            g_message("idle detection: %s",
                      blink_idle_mechanism_name(candidate->mechanism));
        }
        activity->dbus_fallback_pending = false;
        activity->dbus_has_failed = false;
    }
    activity_unref(activity);
}

static void dbus_idle_call_candidate(BlinkActivity *activity) {
    if (activity->disposed || activity->session_bus == NULL ||
        activity->dbus_in_flight ||
        activity->dbus_candidate_index >= BLINK_DBUS_IDLE_CANDIDATE_COUNT) {
        return;
    }
    const BlinkDbusIdleCandidate *candidate =
        &dbus_idle_candidates[activity->dbus_candidate_index];
    activity->dbus_in_flight = true;
    /* NO_AUTO_START: probing must never launch a screensaver service. */
    g_dbus_connection_call(activity->session_bus, candidate->bus_name,
                           candidate->object_path, candidate->interface_name,
                           candidate->method_name, NULL,
                           G_VARIANT_TYPE(candidate->reply_type),
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, 1000,
                           activity->dbus_cancellable,
                           on_dbus_idle_call_done, activity_ref(activity));
}

static void on_session_bus_ready(GObject *source, GAsyncResult *res,
                                 gpointer user_data) {
    (void)source;
    BlinkActivity *activity = user_data;
    GError *error = NULL;
    GDBusConnection *bus = g_bus_get_finish(res, &error);
    activity->dbus_in_flight = false;
    if (bus == NULL) {
        if (error != NULL) {
            g_error_free(error);
        }
        dbus_idle_failed(activity);
        activity_unref(activity);
        return;
    }
    if (activity->disposed) {
        g_object_unref(bus);
        activity_unref(activity);
        return;
    }
    activity->session_bus = bus;
    dbus_idle_call_candidate(activity);
    activity_unref(activity);
}

static void start_dbus_idle_fallback(BlinkActivity *activity) {
    if (activity->disposed || activity->dbus_in_flight) {
        return;
    }
    activity->dbus_fallback_pending = true;
    if (activity->session_bus != NULL) {
        dbus_idle_call_candidate(activity);
        return;
    }
    activity->dbus_in_flight = true;
    g_bus_get(G_BUS_TYPE_SESSION, activity->dbus_cancellable,
              on_session_bus_ready, activity_ref(activity));
}

/* ------------------------------------------------------------------ */
/* ext-idle-notify-v1                                                  */
/* ------------------------------------------------------------------ */

#ifdef HAVE_EXT_IDLE_NOTIFY

static void on_ext_idled(void *data,
                         struct ext_idle_notification_v1 *notification) {
    (void)notification;
    BlinkActivity *activity = data;
    blink_idle_state_ext_idled(&activity->idle, monotonic_ms(),
                               BLINK_EXT_IDLE_TIMEOUT_MS);
}

static void on_ext_resumed(void *data,
                           struct ext_idle_notification_v1 *notification) {
    (void)notification;
    BlinkActivity *activity = data;
    blink_idle_state_ext_resumed(&activity->idle);
}

static const struct ext_idle_notification_v1_listener ext_idle_listener = {
    .idled = on_ext_idled,
    .resumed = on_ext_resumed,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
    BlinkActivity *activity = data;
    if (strcmp(interface, wl_seat_interface.name) == 0 &&
        activity->wl_seat == NULL) {
        activity->wl_seat_name = name;
        activity->wl_seat = wl_registry_bind(
            registry, name, &wl_seat_interface, version < 1 ? version : 1);
    } else if (strcmp(interface, ext_idle_notifier_v1_interface.name) == 0 &&
               activity->idle_notifier == NULL) {
        activity->idle_notifier_name = name;
        activity->idle_notifier = wl_registry_bind(
            registry, name, &ext_idle_notifier_v1_interface,
            version < 1 ? version : 1);
    }
}

static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name) {
    (void)registry;
    BlinkActivity *activity = data;
    if (name == activity->wl_seat_name ||
        name == activity->idle_notifier_name) {
        /* Seat or notifier vanished. Mark failed; the next idle query
         * tears this down and starts the D-Bus fallback instead of
         * trusting a dead protocol object. */
        activity->ext_failed = true;
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

static gboolean on_wl_display_readable(GIOChannel *channel,
                                       GIOCondition condition,
                                       gpointer user_data) {
    (void)channel;
    BlinkActivity *activity = user_data;
    if (activity->wl_display == NULL ||
        (condition & (G_IO_ERR | G_IO_HUP)) != 0) {
        activity->ext_failed = true;
        activity->wl_watch_id = 0;
        return G_SOURCE_REMOVE;
    }
    while (wl_display_prepare_read(activity->wl_display) != 0) {
        if (wl_display_dispatch_pending(activity->wl_display) == -1) {
            activity->ext_failed = true;
            activity->wl_watch_id = 0;
            return G_SOURCE_REMOVE;
        }
    }
    if (wl_display_read_events(activity->wl_display) == -1 ||
        wl_display_dispatch_pending(activity->wl_display) == -1) {
        activity->ext_failed = true;
        activity->wl_watch_id = 0;
        return G_SOURCE_REMOVE;
    }
    wl_display_flush(activity->wl_display);
    return G_SOURCE_CONTINUE;
}

static void teardown_ext_idle(BlinkActivity *activity) {
    if (activity->wl_watch_id != 0) {
        g_source_remove(activity->wl_watch_id);
        activity->wl_watch_id = 0;
    }
    if (activity->wl_channel != NULL) {
        g_io_channel_unref(activity->wl_channel);
        activity->wl_channel = NULL;
    }
    if (activity->idle_notification != NULL) {
        ext_idle_notification_v1_destroy(activity->idle_notification);
        activity->idle_notification = NULL;
    }
    if (activity->idle_notifier != NULL) {
        ext_idle_notifier_v1_destroy(activity->idle_notifier);
        activity->idle_notifier = NULL;
    }
    if (activity->wl_seat != NULL) {
        wl_proxy_destroy((struct wl_proxy *)activity->wl_seat);
        activity->wl_seat = NULL;
    }
    if (activity->wl_registry != NULL) {
        wl_proxy_destroy((struct wl_proxy *)activity->wl_registry);
        activity->wl_registry = NULL;
    }
    if (activity->wl_display != NULL) {
        wl_display_disconnect(activity->wl_display);
        activity->wl_display = NULL;
    }
    activity->ext_failed = false;
}

/* Connect a private Wayland display just for idle notification. GTK
 * keeps its own connection for windows, so this never interferes with
 * overlay placement, focus, or keyboard handling. Returns false when
 * the compositor does not advertise the protocol or a seat, leaving
 * the caller to use the D-Bus fallback. */
static bool start_ext_idle(BlinkActivity *activity) {
    activity->wl_display = wl_display_connect(NULL);
    if (activity->wl_display == NULL) {
        return false;
    }
    activity->wl_registry = wl_display_get_registry(activity->wl_display);
    if (activity->wl_registry == NULL) {
        teardown_ext_idle(activity);
        return false;
    }
    wl_registry_add_listener(activity->wl_registry, &registry_listener,
                             activity);
    if (wl_display_roundtrip(activity->wl_display) == -1 ||
        activity->wl_seat == NULL || activity->idle_notifier == NULL) {
        teardown_ext_idle(activity);
        return false;
    }

    activity->idle_notification = ext_idle_notifier_v1_get_idle_notification(
        activity->idle_notifier, BLINK_EXT_IDLE_TIMEOUT_MS,
        activity->wl_seat);
    if (activity->idle_notification == NULL) {
        teardown_ext_idle(activity);
        return false;
    }
    ext_idle_notification_v1_add_listener(activity->idle_notification,
                                          &ext_idle_listener, activity);
    /* The mechanism is live even before the first idled event: not
     * idled yet simply means the user is active. */
    activity->idle.mechanism = BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY;
    if (wl_display_roundtrip(activity->wl_display) == -1) {
        blink_idle_state_clear(&activity->idle);
        teardown_ext_idle(activity);
        return false;
    }

    int fd = wl_display_get_fd(activity->wl_display);
    activity->wl_channel = g_io_channel_unix_new(fd);
    g_io_channel_set_encoding(activity->wl_channel, NULL, NULL);
    g_io_channel_set_buffered(activity->wl_channel, FALSE);
    activity->wl_watch_id = g_io_add_watch(
        activity->wl_channel, G_IO_IN | G_IO_ERR | G_IO_HUP,
        on_wl_display_readable, activity);
    wl_display_flush(activity->wl_display);
    return true;
}

#endif /* HAVE_EXT_IDLE_NOTIFY */

/* ------------------------------------------------------------------ */
/* Lifecycle                                                           */
/* ------------------------------------------------------------------ */

static bool g_x11_error = false;

static int ignore_x_error(Display *display, XErrorEvent *event) {
    (void)display;
    (void)event;
    g_x11_error = true;
    return 0;
}

BlinkActivity *blink_activity_new(void) {
    BlinkActivity *activity = calloc(1, sizeof(*activity));
    if (activity == NULL) {
        return NULL;
    }
    activity->ref_count = 1;
    blink_idle_state_init(&activity->idle);
    activity->dbus_cancellable = g_cancellable_new();

    if (blink_display_backend_current() == BLINK_DISPLAY_BACKEND_WAYLAND) {
        activity->wayland = true;
        /* XWayland would only report X11 clients, so never open the X11
         * display here. Prefer the compositor idle protocol, then the
         * session D-Bus services, and stay unavailable rather than
         * guessing when neither answers. Fullscreen detection has no
         * portable Wayland equivalent and stays off. */
#ifdef HAVE_EXT_IDLE_NOTIFY
        if (start_ext_idle(activity)) {
            g_message("idle detection: ext-idle-notify-v1");
            return activity;
        }
        g_message("idle detection: compositor does not offer "
                  "ext-idle-notify-v1, trying session D-Bus services");
#else
        g_message("idle detection: built without ext-idle-notify-v1 "
                  "support, trying session D-Bus services");
#endif
        start_dbus_idle_fallback(activity);
        return activity;
    }

    activity->display = XOpenDisplay(NULL);
    if (activity->display == NULL) {
        return activity;
    }

    int event_base = 0;
    int error_base = 0;
    if (XScreenSaverQueryExtension(activity->display, &event_base,
                                   &error_base)) {
        activity->ss_info = XScreenSaverAllocInfo();
        activity->has_xss = (activity->ss_info != NULL);
        if (activity->has_xss) {
            activity->idle.mechanism = BLINK_IDLE_MECHANISM_XSCREENSAVER;
        }
    }

    activity->atom_active_window =
        XInternAtom(activity->display, "_NET_ACTIVE_WINDOW", False);
    activity->atom_wm_state =
        XInternAtom(activity->display, "_NET_WM_STATE", False);
    activity->atom_wm_state_fullscreen =
        XInternAtom(activity->display, "_NET_WM_STATE_FULLSCREEN", False);
    activity->atom_wm_pid =
        XInternAtom(activity->display, "_NET_WM_PID", False);

    return activity;
}

const char *blink_activity_idle_mechanism_name(BlinkActivity *activity) {
    if (activity == NULL) {
        return "unavailable";
    }
    if (activity->idle.mechanism == BLINK_IDLE_MECHANISM_NONE &&
        activity->dbus_fallback_pending) {
        return "session D-Bus (probing)";
    }
    return blink_idle_mechanism_name(activity->idle.mechanism);
}

bool blink_activity_get_idle_ms(BlinkActivity *activity, int64_t *out_idle_ms) {
    if (activity == NULL || out_idle_ms == NULL || activity->disposed) {
        return false;
    }

    if (activity->wayland) {
        int64_t now_ms = monotonic_ms();
#ifdef HAVE_EXT_IDLE_NOTIFY
        if (activity->ext_failed) {
            teardown_ext_idle(activity);
            blink_idle_state_clear(&activity->idle);
            g_warning("idle detection: ext-idle-notify-v1 connection "
                      "lost, trying session D-Bus services");
            start_dbus_idle_fallback(activity);
            return false;
        }
        if (activity->idle.mechanism ==
            BLINK_IDLE_MECHANISM_EXT_IDLE_NOTIFY) {
            return blink_idle_state_ext_idle_ms(&activity->idle, now_ms,
                                                out_idle_ms);
        }
#endif
        if (activity->idle.mechanism ==
                BLINK_IDLE_MECHANISM_MUTTER_IDLE_MONITOR ||
            activity->idle.mechanism ==
                BLINK_IDLE_MECHANISM_FREEDESKTOP_SCREENSAVER) {
            if (now_ms - activity->idle.sample_at_ms >
                BLINK_DBUS_IDLE_REFRESH_MS) {
                dbus_idle_call_candidate(activity);
            }
            return blink_idle_state_sample_idle_ms(
                &activity->idle, now_ms, BLINK_DBUS_IDLE_MAX_AGE_MS,
                out_idle_ms);
        }
        /* Nothing answered yet. Retry the probe occasionally in case a
         * session service appeared after startup. */
        if (!activity->dbus_in_flight && activity->dbus_has_failed &&
            now_ms - activity->dbus_last_failure_ms >
                BLINK_DBUS_IDLE_RETRY_MS) {
            start_dbus_idle_fallback(activity);
        }
        return false;
    }

    if (activity->display == NULL || !activity->has_xss ||
        activity->ss_info == NULL) {
        return false;
    }

    Window root = DefaultRootWindow(activity->display);
    if (!XScreenSaverQueryInfo(activity->display, root, activity->ss_info)) {
        return false;
    }

    *out_idle_ms = (int64_t)activity->ss_info->idle;
    return true;
}

static Window get_active_window(BlinkActivity *activity) {
    if (activity->atom_active_window == None) {
        return None;
    }

    Atom actual_type = None;
    int actual_format = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *data = NULL;

    Window root = DefaultRootWindow(activity->display);
    int rc = XGetWindowProperty(activity->display, root,
                                activity->atom_active_window, 0, 1, False,
                                XA_WINDOW, &actual_type, &actual_format,
                                &nitems, &bytes_after, &data);

    Window win = None;
    if (rc == Success && actual_type == XA_WINDOW && actual_format == 32 &&
        nitems >= 1 && data != NULL) {
        win = *(const Window *)data;
    }
    if (data != NULL) {
        XFree(data);
    }
    return win;
}

static bool is_own_window(BlinkActivity *activity, Window win) {
    if (activity->atom_wm_pid == None) {
        return false;
    }

    Atom actual_type = None;
    int actual_format = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *data = NULL;

    g_x11_error = false;
    int rc = XGetWindowProperty(activity->display, win, activity->atom_wm_pid,
                                0, 1, False, XA_CARDINAL, &actual_type,
                                &actual_format, &nitems, &bytes_after, &data);

    bool own = false;
    if (!g_x11_error && rc == Success && actual_type == XA_CARDINAL &&
        actual_format == 32 && nitems >= 1 && data != NULL) {
        unsigned long pid = *(const unsigned long *)data;
        own = (pid == (unsigned long)getpid());
    }
    if (data != NULL) {
        XFree(data);
    }
    return own;
}

bool blink_activity_is_fullscreen(BlinkActivity *activity) {
    if (activity == NULL || activity->display == NULL ||
        activity->atom_wm_state == None ||
        activity->atom_wm_state_fullscreen == None) {
        return false;
    }

    Window root = DefaultRootWindow(activity->display);
    Window active = get_active_window(activity);
    if (active == None || active == root) {
        return false;
    }

    bool fullscreen = false;
    unsigned long offset = 0;
    XErrorHandler prev_handler = XSetErrorHandler(ignore_x_error);

    if (is_own_window(activity, active)) {
        XSetErrorHandler(prev_handler);
        return false;
    }

    for (;;) {
        Atom actual_type = None;
        int actual_format = 0;
        unsigned long nitems = 0;
        unsigned long bytes_after = 0;
        unsigned char *data = NULL;

        g_x11_error = false;
        int rc = XGetWindowProperty(activity->display, active,
                                    activity->atom_wm_state, (long)offset, 64,
                                    False, XA_ATOM, &actual_type,
                                    &actual_format, &nitems, &bytes_after,
                                    &data);
        if (g_x11_error || rc != Success || actual_type != XA_ATOM ||
            actual_format != 32 || data == NULL) {
            if (data != NULL) {
                XFree(data);
            }
            break;
        }

        const Atom *atoms = (const Atom *)data;
        for (unsigned long i = 0; i < nitems; i++) {
            if (atoms[i] == activity->atom_wm_state_fullscreen) {
                fullscreen = true;
                break;
            }
        }
        XFree(data);

        if (fullscreen || bytes_after == 0 || nitems == 0) {
            break;
        }
        offset += nitems;
    }

    XSetErrorHandler(prev_handler);
    return fullscreen;
}

static void activity_destroy(BlinkActivity *activity) {
#ifdef HAVE_EXT_IDLE_NOTIFY
    teardown_ext_idle(activity);
#endif
    g_clear_object(&activity->session_bus);
    g_clear_object(&activity->dbus_cancellable);
    if (activity->ss_info != NULL) {
        XFree(activity->ss_info);
        activity->ss_info = NULL;
    }
    if (activity->display != NULL) {
        XCloseDisplay(activity->display);
        activity->display = NULL;
    }
    free(activity);
}

void blink_activity_free(BlinkActivity *activity) {
    if (activity == NULL) {
        return;
    }
    /* Async D-Bus callbacks hold their own reference and check disposed,
     * so the struct outlives them without use after free. */
    activity->disposed = true;
    if (activity->dbus_cancellable != NULL) {
        g_cancellable_cancel(activity->dbus_cancellable);
    }
#ifdef HAVE_EXT_IDLE_NOTIFY
    if (activity->wl_watch_id != 0) {
        g_source_remove(activity->wl_watch_id);
        activity->wl_watch_id = 0;
    }
#endif
    activity_unref(activity);
}

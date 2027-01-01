# Wayland support

Blink detects whether GTK opened an X11 or Wayland display. The X11 path is unchanged. On Wayland, Blink uses the optional gtk-layer-shell library when it was available at build time and the compositor advertises the wlr-layer-shell protocol, and it detects idle time through the compositor or session services described below.

## Why layer shell

Wayland clients cannot position ordinary windows, keep them above other windows, or cover every monitor by setting global coordinates. The layer shell protocol is designed for panels, notifications, and overlays. Blink anchors one break surface to all four edges of each monitor in the overlay layer. The warning toast is anchored to the bottom right corner of the primary monitor with a 24 pixel margin.

The break surface requests keyboard input on demand rather than exclusive keyboard access, and the warning toast requests no keyboard input at all. Blink never takes a keyboard or pointer grab. Escape, the action buttons, and the existing timers therefore remain the ways out of a break, and the compositor stays in control of focus.

## Idle detection

XScreenSaver values would only describe XWayland clients in a Wayland session, so Blink does not open that display on Wayland. Instead it picks the first idle source that answers, and logs which one was selected:

1. **ext-idle-notify-v1** when the build included it and the compositor advertises it. Blink opens a private Wayland connection for this, separate from GTK, and creates a one second idle notification for the seat. The compositor reports when the seat becomes idle and when activity resumes, and Blink derives the idle duration from those events. Because this uses `get_idle_notification`, an active idle inhibitor, for example a video player, correctly counts as not idle.
2. **org.gnome.Mutter.IdleMonitor** (`GetIdletime`, milliseconds) over the session bus. This is the GNOME path, where layer shell is unavailable.
3. **org.freedesktop.ScreenSaver** (`GetSessionIdleTime`, seconds) over the session bus, for other desktops that provide it.

D-Bus probing never auto starts a service. Samples are refreshed asynchronously, extrapolated briefly between refreshes, and dropped when they go stale, so a service that disappears cannot keep the user idle forever. If the ext-idle-notify connection is lost, or no source answers at all, Blink logs a warning, keeps running breaks on the normal timer, and retries the D-Bus probe periodically. Idle based pausing and cycle resets simply stay off until a source answers, rather than guessing from XWayland input.

Fullscreen suppression still has no portable Wayland equivalent and stays unavailable on Wayland. It is unchanged on X11.

## Compositor behavior

Expected behavior from the protocols each compositor advertises. Rows marked not verified were not tested on real hardware for this change; please update the status when you test one, and include the startup log line with the compositor name and version in bug reports.

| Session | Overlay | Idle detection | Status |
| --- | --- | --- | --- |
| Sway and other wlroots compositors | Layer shell overlay on each monitor | ext-idle-notify-v1 | Not verified on hardware yet |
| KDE Plasma | Layer shell overlay on each monitor | ext-idle-notify-v1 | Not verified on hardware yet |
| Hyprland | Layer shell overlay on each monitor | ext-idle-notify-v1 | Not verified on hardware yet |
| GNOME | No layer shell protocol, so Blink logs a warning and uses regular fullscreen GTK windows | org.gnome.Mutter.IdleMonitor | Not verified on hardware yet |
| Other Wayland compositors | Layer shell when advertised, otherwise regular fullscreen GTK windows | ext-idle-notify-v1, else org.freedesktop.ScreenSaver, else unavailable with a logged warning | Not verified on hardware yet |
| X11 | Existing X11 placement path | XScreenSaver, unchanged | Existing behavior |
| XWayland inside a Wayland session | Treated as Wayland when GTK opens a Wayland display; a forced X11 backend keeps the X11 path and only sees X11 client input | Same as the backend GTK opened | Not verified on hardware yet |

Tray visibility still depends on the desktop providing a StatusNotifier host. Some Wayland desktops need an extension or a bar with tray support.

## Known limits

Monitor hotplug rebuilds use the existing GTK monitor signals. Fractional scaling is handled by GTK and the compositor because the layer surface is anchored to the output instead of sized from global coordinates.

The ext-idle-notify idle duration is derived from a one second notification, so it can lag the true idle time by up to about a second around the moment the seat becomes idle. Break thresholds are measured in minutes, so this does not change when pauses and resets trigger in practice.

## Building

The Wayland dependencies are optional and controlled by one Meson feature option. Layer shell needs gtk-layer-shell. Idle detection additionally needs wayland-client, wayland-protocols, and wayland-scanner at build time:

```sh
meson setup build -Dwayland=enabled
meson compile -C build
meson test -C build
```

Use `-Dwayland=disabled` for an X11 only build with no Wayland dependencies. The default `auto` value enables each piece when its dependencies are installed and otherwise keeps the fallback paths, including the session D-Bus idle services, which need no extra build dependency.

At startup Blink logs the detected backend, whether layer shell is available, and which idle mechanism was selected. That log line is the first thing to include in a Wayland bug report, together with the compositor name and version.

## Manual test checklist

1. Start Blink in a Sway, KDE Plasma, or Hyprland session and confirm the startup log says layer shell is available and idle detection is ext-idle-notify-v1.
2. Trigger a break with one monitor and with multiple monitors. Every output should be covered.
3. Dismiss with Escape and with each action button. Confirm no keyboard grab is taken, for example by switching workspace during a break.
4. Confirm the warning toast appears at the bottom right of the primary monitor and does not take keyboard focus.
5. Leave the session idle past the idle pause threshold with short test intervals, for example `--idle-pause-seconds 10 --idle-reset-seconds 20`, and confirm the timer pauses, then resets, and resumes on input.
6. Repeat in GNOME and confirm the layer shell warning is logged, a regular fullscreen window still appears, and idle detection reports org.gnome.Mutter.IdleMonitor.
7. Repeat in an X11 session and confirm placement, idle detection, and fullscreen suppression behave as before.

#include "tray.h"

#include <gtk/gtk.h>
#include <libayatana-appindicator/app-indicator.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct BlinkTray {
    AppIndicator *indicator;
    GtkWidget *menu;
    GtkWidget *status_item;
    GtkWidget *pause_item;
    GtkWidget *break_now_item;
    GtkWidget *focus_pomodoro_item;
    GtkWidget *focus_deep_work_item;
    GtkWidget *focus_custom_item;
    GtkWidget *focus_pause_item;
    GtkWidget *focus_stop_item;
    GtkWidget *pause_30m_item;
    GtkWidget *pause_1h_item;
    GtkWidget *water_toggle_item;
    GtkWidget *water_add_item;
    BlinkTrayCallbacks callbacks;
    char last_label[32];
    char last_status[64];
    bool last_paused;
    bool last_in_break;
    bool has_state;
    BlinkFocusState focus_state;
};

static const char *choose_icon_name(void) {
    static const char *const candidates[] = {
        "blink-tray-symbolic",
        "io.github.francescaclementine.blink",
        "xsi-eye-symbolic",
        "view-reveal-symbolic",
        "appointment-soon",
        "preferences-desktop-display",
    };

    GtkIconTheme *theme = gtk_icon_theme_get_default();
    if (theme != NULL) {
        for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]);
             i++) {
            if (gtk_icon_theme_has_icon(theme, candidates[i])) {
                return candidates[i];
            }
        }
    }

    return "appointment-soon";
}

static void on_pause_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_toggle_pause != NULL) {
        tray->callbacks.on_toggle_pause(tray->callbacks.user_data);
    }
}

static void on_pause_30m_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_pause_for != NULL) {
        tray->callbacks.on_pause_for(BLINK_PAUSE_30_MIN_SECONDS,
                                     tray->callbacks.user_data);
    }
}

static void on_pause_1h_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_pause_for != NULL) {
        tray->callbacks.on_pause_for(BLINK_PAUSE_1_HOUR_SECONDS,
                                     tray->callbacks.user_data);
    }
}

static void on_break_now_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_break_now != NULL) {
        tray->callbacks.on_break_now(tray->callbacks.user_data);
    }
}

static void start_focus(BlinkTray *tray, int64_t work_seconds,
                        int64_t break_seconds) {
    if (tray->callbacks.on_focus_start != NULL) {
        tray->callbacks.on_focus_start(work_seconds, break_seconds,
                                       tray->callbacks.user_data);
    }
}

static void on_focus_pomodoro_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    start_focus(user_data, BLINK_FOCUS_POMODORO_WORK_SECONDS,
                BLINK_FOCUS_POMODORO_BREAK_SECONDS);
}

static void on_focus_deep_work_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    start_focus(user_data, BLINK_FOCUS_DEEP_WORK_SECONDS,
                BLINK_FOCUS_DEEP_WORK_BREAK_SECONDS);
}

static void on_focus_custom_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Custom focus session", NULL, GTK_DIALOG_MODAL, "Cancel",
        GTK_RESPONSE_CANCEL, "Start", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);

    GtkWidget *work_label = gtk_label_new("Focus duration (minutes)");
    GtkWidget *break_label = gtk_label_new("Restorative break (minutes)");
    GtkWidget *work_spin = gtk_spin_button_new_with_range(1, 480, 1);
    GtkWidget *break_spin = gtk_spin_button_new_with_range(1, 60, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(work_spin), 25);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(break_spin), 5);
    gtk_grid_attach(GTK_GRID(grid), work_label, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), work_spin, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), break_label, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), break_spin, 1, 1, 1, 1);
    gtk_container_add(GTK_CONTAINER(content), grid);
    gtk_widget_show_all(dialog);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        start_focus(tray,
                    (int64_t)gtk_spin_button_get_value_as_int(
                        GTK_SPIN_BUTTON(work_spin)) * 60,
                    (int64_t)gtk_spin_button_get_value_as_int(
                        GTK_SPIN_BUTTON(break_spin)) * 60);
    }
    gtk_widget_destroy(dialog);
}

static void on_focus_pause_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->focus_state == BLINK_FOCUS_RUNNING) {
        if (tray->callbacks.on_focus_pause != NULL) {
            tray->callbacks.on_focus_pause(tray->callbacks.user_data);
        }
    } else if (tray->focus_state == BLINK_FOCUS_PAUSED &&
               tray->callbacks.on_focus_resume != NULL) {
        tray->callbacks.on_focus_resume(tray->callbacks.user_data);
    }
}

static void on_focus_stop_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_focus_stop != NULL) {
        tray->callbacks.on_focus_stop(tray->callbacks.user_data);
    }
}

static void on_stats_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_stats != NULL) {
        tray->callbacks.on_stats(tray->callbacks.user_data);
    }
}

static void on_settings_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_settings != NULL) {
        tray->callbacks.on_settings(tray->callbacks.user_data);
    }
}

static void on_quit_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_quit != NULL) {
        tray->callbacks.on_quit(tray->callbacks.user_data);
    }
}

static void on_water_toggled(GtkCheckMenuItem *item, gpointer user_data) {
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_water_toggle != NULL) {
        tray->callbacks.on_water_toggle(gtk_check_menu_item_get_active(item),
                                        tray->callbacks.user_data);
    }
}

static void on_water_add_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    BlinkTray *tray = user_data;
    if (tray->callbacks.on_water_add != NULL) {
        tray->callbacks.on_water_add(tray->callbacks.user_data);
    }
}

BlinkTray *blink_tray_new(const BlinkTrayCallbacks *callbacks) {
    BlinkTray *tray = calloc(1, sizeof(*tray));
    if (tray == NULL) {
        return NULL;
    }

    if (callbacks != NULL) {
        tray->callbacks = *callbacks;
    }

    const char *icon_name = choose_icon_name();
    tray->indicator = app_indicator_new("blink", icon_name,
                                        APP_INDICATOR_CATEGORY_APPLICATION_STATUS);
    if (tray->indicator == NULL) {
        free(tray);
        return NULL;
    }

    app_indicator_set_title(tray->indicator, "Blink");
    app_indicator_set_icon_full(tray->indicator, icon_name, "Blink");
    app_indicator_set_status(tray->indicator, APP_INDICATOR_STATUS_ACTIVE);

    tray->menu = gtk_menu_new();

    tray->status_item = gtk_menu_item_new_with_label("Next break in --:--");
    gtk_widget_set_sensitive(tray->status_item, FALSE);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->status_item);

    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu),
                          gtk_separator_menu_item_new());

    tray->pause_item = gtk_menu_item_new_with_label("Pause");
    g_signal_connect(tray->pause_item, "activate",
                     G_CALLBACK(on_pause_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->pause_item);

    tray->pause_30m_item = gtk_menu_item_new_with_label("Pause for 30 min");
    g_signal_connect(tray->pause_30m_item, "activate",
                     G_CALLBACK(on_pause_30m_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->pause_30m_item);

    tray->pause_1h_item = gtk_menu_item_new_with_label("Pause for 1 hour");
    g_signal_connect(tray->pause_1h_item, "activate",
                     G_CALLBACK(on_pause_1h_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->pause_1h_item);

    tray->break_now_item = gtk_menu_item_new_with_label("Break now");
    g_signal_connect(tray->break_now_item, "activate",
                     G_CALLBACK(on_break_now_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->break_now_item);

    GtkWidget *focus_item = gtk_menu_item_new_with_label("Focus session");
    GtkWidget *focus_menu = gtk_menu_new();
    tray->focus_pomodoro_item = gtk_menu_item_new_with_label("Pomodoro (25/5)");
    tray->focus_deep_work_item = gtk_menu_item_new_with_label("Deep work (50/10)");
    tray->focus_custom_item =
        gtk_menu_item_new_with_label("Custom session\xe2\x80\xa6");
    tray->focus_pause_item = gtk_menu_item_new_with_label("Pause focus");
    tray->focus_stop_item = gtk_menu_item_new_with_label("Stop focus");
    g_signal_connect(tray->focus_pomodoro_item, "activate",
                     G_CALLBACK(on_focus_pomodoro_activate), tray);
    g_signal_connect(tray->focus_deep_work_item, "activate",
                     G_CALLBACK(on_focus_deep_work_activate), tray);
    g_signal_connect(tray->focus_custom_item, "activate",
                     G_CALLBACK(on_focus_custom_activate), tray);
    g_signal_connect(tray->focus_pause_item, "activate",
                     G_CALLBACK(on_focus_pause_activate), tray);
    g_signal_connect(tray->focus_stop_item, "activate",
                     G_CALLBACK(on_focus_stop_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu), tray->focus_pomodoro_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu), tray->focus_deep_work_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu), tray->focus_custom_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu),
                          gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu), tray->focus_pause_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(focus_menu), tray->focus_stop_item);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(focus_item), focus_menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), focus_item);

    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu),
                          gtk_separator_menu_item_new());

    tray->water_toggle_item = gtk_check_menu_item_new_with_label("Track water");
    g_signal_connect(tray->water_toggle_item, "toggled",
                     G_CALLBACK(on_water_toggled), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->water_toggle_item);

    tray->water_add_item = gtk_menu_item_new_with_label("Add 250 ml");
    g_signal_connect(tray->water_add_item, "activate",
                     G_CALLBACK(on_water_add_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), tray->water_add_item);

    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu),
                          gtk_separator_menu_item_new());

    GtkWidget *stats_item = gtk_menu_item_new_with_label("Stats\xe2\x80\xa6");
    g_signal_connect(stats_item, "activate", G_CALLBACK(on_stats_activate),
                     tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), stats_item);

    GtkWidget *settings_item = gtk_menu_item_new_with_label("Settings\xe2\x80\xa6");
    g_signal_connect(settings_item, "activate",
                     G_CALLBACK(on_settings_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), settings_item);

    GtkWidget *quit_item = gtk_menu_item_new_with_label("Quit");
    g_signal_connect(quit_item, "activate", G_CALLBACK(on_quit_activate), tray);
    gtk_menu_shell_append(GTK_MENU_SHELL(tray->menu), quit_item);

    gtk_widget_show_all(tray->menu);
    app_indicator_set_menu(tray->indicator, GTK_MENU(tray->menu));
    return tray;
}

static void format_tray_remaining(int64_t seconds,
                                  char *buf,
                                  size_t buf_size) {
    if (seconds > 60) {
        int64_t mins = (seconds + 59) / 60;
        if (mins >= 60) {
            snprintf(buf, buf_size, "%lldh %02lldm", (long long)(mins / 60),
                     (long long)(mins % 60));
        } else {
            snprintf(buf, buf_size, "%lldm", (long long)mins);
        }
        return;
    }
    blink_timer_format_remaining(seconds, buf, buf_size);
}

void blink_tray_update(BlinkTray *tray,
                       BlinkTimerState state,
                       uint32_t pause_reasons,
                       bool break_deferred,
                       int64_t remaining_seconds,
                       int64_t pause_remaining_seconds) {
    if (tray == NULL || tray->indicator == NULL) {
        return;
    }

    char time_buf[24];
    format_tray_remaining(remaining_seconds, time_buf, sizeof(time_buf));

    char label[32];
    char status[64];

    switch (state) {
    case BLINK_TIMER_BREAK:
        snprintf(label, sizeof(label), "%s", time_buf);
        snprintf(status, sizeof(status), "Break in progress \xe2\x80\x94 %s",
                 time_buf);
        break;
    case BLINK_TIMER_SNOOZED:
        if (break_deferred) {
            snprintf(label, sizeof(label), "Delayed");
            snprintf(status, sizeof(status), "Break delayed (fullscreen)");
        } else {
            snprintf(label, sizeof(label), "%s", time_buf);
            snprintf(status, sizeof(status), "Snoozed \xe2\x80\x94 break in %s",
                     time_buf);
        }
        break;
    case BLINK_TIMER_PAUSED:
        if ((pause_reasons & BLINK_PAUSE_LOCK) != 0) {
            snprintf(label, sizeof(label), "Locked");
            snprintf(status, sizeof(status),
                     "Screen locked \xe2\x80\x94 %s left", time_buf);
        } else if ((pause_reasons & BLINK_PAUSE_MANUAL) != 0) {
            snprintf(label, sizeof(label), "Paused");
            if (pause_remaining_seconds > 0) {
                char pause_buf[24];
                format_tray_remaining(pause_remaining_seconds, pause_buf,
                                      sizeof(pause_buf));
                snprintf(status, sizeof(status), "Paused for %s", pause_buf);
            } else {
                snprintf(status, sizeof(status), "Paused \xe2\x80\x94 %s left",
                         time_buf);
            }
        } else {
            snprintf(label, sizeof(label), "Idle");
            snprintf(status, sizeof(status),
                     "Paused (idle) \xe2\x80\x94 %s left", time_buf);
        }
        break;
    case BLINK_TIMER_WORK:
    default:
        if (break_deferred) {
            snprintf(label, sizeof(label), "Delayed");
            snprintf(status, sizeof(status), "Break delayed (fullscreen)");
        } else {
            snprintf(label, sizeof(label), "%s", time_buf);
            snprintf(status, sizeof(status), "Next break in %s", time_buf);
        }
        break;
    }

    if (strcmp(tray->last_label, label) != 0) {
        app_indicator_set_label(tray->indicator, label, "88:88");
        snprintf(tray->last_label, sizeof(tray->last_label), "%s", label);
    }

    if (strcmp(tray->last_status, status) != 0) {
        gtk_menu_item_set_label(GTK_MENU_ITEM(tray->status_item), status);
        snprintf(tray->last_status, sizeof(tray->last_status), "%s", status);
    }

    bool paused = (pause_reasons & BLINK_PAUSE_MANUAL) != 0;
    if (!tray->has_state || tray->last_paused != paused) {
        gtk_menu_item_set_label(GTK_MENU_ITEM(tray->pause_item),
                                paused ? "Resume" : "Pause");
        tray->last_paused = paused;
    }

    bool in_break = (state == BLINK_TIMER_BREAK);
    if (!tray->has_state || tray->last_in_break != in_break) {
        gtk_widget_set_sensitive(tray->break_now_item, !in_break);
        tray->last_in_break = in_break;
    }

    tray->has_state = true;
}

void blink_tray_update_focus(BlinkTray *tray,
                             BlinkFocusState focus_state,
                             int64_t focus_remaining_seconds,
                             bool focus_rest_active,
                             bool can_start_focus) {
    if (tray == NULL || tray->indicator == NULL) {
        return;
    }

    bool focus_active = focus_state != BLINK_FOCUS_STOPPED;
    bool restricted = focus_active || focus_rest_active;
    gtk_widget_set_sensitive(tray->focus_pomodoro_item, can_start_focus);
    gtk_widget_set_sensitive(tray->focus_deep_work_item, can_start_focus);
    gtk_widget_set_sensitive(tray->focus_custom_item, can_start_focus);
    gtk_widget_set_sensitive(tray->focus_pause_item, focus_active);
    gtk_widget_set_sensitive(tray->focus_stop_item, focus_active);
    gtk_widget_set_sensitive(tray->pause_item, !restricted);
    gtk_widget_set_sensitive(tray->pause_30m_item, !restricted);
    gtk_widget_set_sensitive(tray->pause_1h_item, !restricted);
    gtk_widget_set_sensitive(tray->break_now_item,
                             !restricted && !tray->last_in_break);
    gtk_menu_item_set_label(GTK_MENU_ITEM(tray->pause_item),
                            restricted ? "Focus active"
                                       : (tray->last_paused ? "Resume"
                                                            : "Pause"));

    char remaining[24];
    format_tray_remaining(focus_remaining_seconds, remaining,
                          sizeof(remaining));
    char label[32];
    char status[64];
    if (focus_state == BLINK_FOCUS_RUNNING) {
        snprintf(label, sizeof(label), "%s", remaining);
        snprintf(status, sizeof(status), "Focus session \xe2\x80\x94 %s remaining",
                 remaining);
    } else if (focus_state == BLINK_FOCUS_PAUSED) {
        snprintf(label, sizeof(label), "Focus paused");
        snprintf(status, sizeof(status), "Focus session paused \xe2\x80\x94 %s left",
                 remaining);
    } else if (focus_rest_active) {
        snprintf(label, sizeof(label), "%s", remaining);
        snprintf(status, sizeof(status), "Restorative break \xe2\x80\x94 %s remaining",
                 remaining);
    } else {
        tray->focus_state = focus_state;
        return;
    }

    app_indicator_set_label(tray->indicator, label, "88:88");
    gtk_menu_item_set_label(GTK_MENU_ITEM(tray->status_item), status);
    gtk_menu_item_set_label(GTK_MENU_ITEM(tray->focus_pause_item),
                            focus_state == BLINK_FOCUS_PAUSED
                                ? "Resume focus"
                                : "Pause focus");
    tray->focus_state = focus_state;
}

void blink_tray_free(BlinkTray *tray) {
    if (tray == NULL) {
        return;
    }

    if (tray->indicator != NULL) {
        app_indicator_set_status(tray->indicator, APP_INDICATOR_STATUS_PASSIVE);
        g_object_unref(tray->indicator);
        tray->indicator = NULL;
    }
    tray->menu = NULL;
    tray->status_item = NULL;
    tray->pause_item = NULL;
    tray->break_now_item = NULL;
    free(tray);
}

void blink_tray_set_water(BlinkTray *tray, bool enabled,
                          int total_ml, int goal_ml) {
    if (tray == NULL) {
        return;
    }

    char label[64];
    snprintf(label, sizeof(label), "Add 250 ml (%d / %d ml)", total_ml, goal_ml);
    gtk_menu_item_set_label(GTK_MENU_ITEM(tray->water_add_item), label);
    gtk_widget_set_sensitive(tray->water_add_item, enabled);
    gtk_check_menu_item_set_active(
        GTK_CHECK_MENU_ITEM(tray->water_toggle_item), enabled);
}

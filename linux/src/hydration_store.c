#include "hydration_store.h"

#include <glib.h>
#include <stdio.h>

char *hydration_default_path(void)
{
    return g_build_filename(g_get_user_data_dir(), "blink", "hydration.csv", NULL);
}

void hydration_load(Hydration *water, const char *path, int today)
{
    char *text = NULL;
    int date, enabled, total, goal;

    hydration_init(water, today);

    if (!g_file_get_contents(path, &text, NULL, NULL))
        return; /* first run: keep the defaults */

    if (sscanf(text, "date,enabled,total_ml,goal_ml %d,%d,%d,%d",
               &date, &enabled, &total, &goal) == 4) {
        water->date = date;
        water->enabled = enabled != 0;
        hydration_add(water, total);
        hydration_set_goal(water, goal);
        hydration_roll_over(water, today);
    }
    g_free(text);
}

bool hydration_save(const Hydration *water, const char *path)
{
    char *dir = g_path_get_dirname(path);
    char *text = g_strdup_printf("date,enabled,total_ml,goal_ml\n%d,%d,%d,%d\n",
                                 water->date, water->enabled,
                                 water->total_ml, water->goal_ml);
    bool ok = g_mkdir_with_parents(dir, 0755) == 0 &&
              g_file_set_contents(path, text, -1, NULL);

    g_free(text);
    g_free(dir);
    return ok;
}

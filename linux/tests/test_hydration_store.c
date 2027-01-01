#undef NDEBUG
#include <assert.h>
#include <glib.h>
#include <glib/gstdio.h>

#include "hydration_store.h"

int main(void)
{
    char *dir = g_dir_make_tmp("blink-XXXXXX", NULL);
    char *path = g_build_filename(dir, "hydration.csv", NULL);
    Hydration water;

    hydration_load(&water, path, 20270101);
    assert(!water.enabled && water.total_ml == 0);

    water.enabled = true;
    hydration_add(&water, HYDRATION_GLASS_ML);
    hydration_set_goal(&water, 3000);
    assert(hydration_save(&water, path));

    hydration_load(&water, path, 20270101);
    assert(water.enabled && water.total_ml == 250 && water.goal_ml == 3000);

    hydration_load(&water, path, 20270102);
    assert(water.total_ml == 0 && water.goal_ml == 3000);

    g_remove(path);
    g_rmdir(dir);
    g_free(path);
    g_free(dir);
    return 0;
}

#undef NDEBUG
#include <assert.h>

#include "hydration.h"

int main(void)
{
    Hydration water;
    HydrationReminder reminder = {0};

    hydration_init(&water, 20270101);
    hydration_add(&water, HYDRATION_GLASS_ML);
    hydration_roll_over(&water, 20270101);
    assert(water.total_ml == 250);

    hydration_add(&water, -500);
    assert(water.total_ml == 0);

    hydration_add(&water, HYDRATION_GLASS_ML);
    hydration_roll_over(&water, 20270102);
    assert(water.total_ml == 0);

    hydration_set_goal(&water, 9000);
    assert(water.goal_ml == HYDRATION_MAX_GOAL_ML);

    assert(!hydration_reminder_tick(&reminder, &water, HYDRATION_REMIND_AFTER_MS));

    water.enabled = true;
    assert(!hydration_reminder_tick(&reminder, &water, HYDRATION_REMIND_AFTER_MS - 1));
    assert(hydration_reminder_tick(&reminder, &water, 1));

    hydration_set_goal(&water, 0);
    assert(water.goal_ml == HYDRATION_MIN_GOAL_ML);

    water.total_ml = water.goal_ml;
    assert(!hydration_reminder_tick(&reminder, &water, HYDRATION_REMIND_AFTER_MS));

    hydration_set_goal(&water, HYDRATION_GOAL_ML);
    water.total_ml = 0;
    assert(!hydration_reminder_tick(&reminder, &water, HYDRATION_REMIND_AFTER_MS - 1));
    hydration_add(&water, HYDRATION_GLASS_ML);
    assert(!hydration_reminder_tick(&reminder, &water, 1));

    return 0;
}

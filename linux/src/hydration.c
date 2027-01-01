#include "hydration.h"

void hydration_init(Hydration *water, int today)
{
    water->date = today;
    water->enabled = false;
    water->total_ml = 0;
    water->goal_ml = HYDRATION_GOAL_ML;
}

void hydration_roll_over(Hydration *water, int today)
{
    if (water->date != today) {
        water->date = today;
        water->total_ml = 0;
    }
}

void hydration_add(Hydration *water, int ml)
{
    water->total_ml += ml;
    if (water->total_ml < 0)
        water->total_ml = 0;
}

void hydration_set_goal(Hydration *water, int ml)
{
    if (ml < HYDRATION_MIN_GOAL_ML)
        ml = HYDRATION_MIN_GOAL_ML;
    if (ml > HYDRATION_MAX_GOAL_ML)
        ml = HYDRATION_MAX_GOAL_ML;
    water->goal_ml = ml;
}

bool hydration_reminder_tick(HydrationReminder *reminder,
                             const Hydration *water, int64_t delta_ms)
{
    if (water->total_ml > reminder->last_total_ml)
        reminder->active_ms = 0;
    reminder->last_total_ml = water->total_ml;

    if (!water->enabled || water->total_ml >= water->goal_ml) {
        reminder->active_ms = 0;
        return false;
    }

    reminder->active_ms += delta_ms;
    if (reminder->active_ms < HYDRATION_REMIND_AFTER_MS)
        return false;

    reminder->active_ms = 0;
    return true;
}

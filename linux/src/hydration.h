#ifndef BLINK_HYDRATION_H
#define BLINK_HYDRATION_H

#include <stdbool.h>
#include <stdint.h>

#define HYDRATION_GLASS_ML 250
#define HYDRATION_GOAL_ML 2000
#define HYDRATION_MIN_GOAL_ML 250
#define HYDRATION_MAX_GOAL_ML 5000
#define HYDRATION_REMIND_AFTER_MS (60 * 60 * 1000LL)

typedef struct {
    int date; /* yyyymmdd */
    bool enabled;
    int total_ml;
    int goal_ml;
} Hydration;

typedef struct {
    int64_t active_ms;
    int last_total_ml;
} HydrationReminder;

void hydration_init(Hydration *water, int today);
void hydration_roll_over(Hydration *water, int today);
void hydration_add(Hydration *water, int ml);
void hydration_set_goal(Hydration *water, int ml);
bool hydration_reminder_tick(HydrationReminder *reminder,
                             const Hydration *water, int64_t delta_ms);

#endif /* BLINK_HYDRATION_H */

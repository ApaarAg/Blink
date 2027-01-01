#ifndef BLINK_PRESETS_H
#define BLINK_PRESETS_H

typedef enum { GENTLE, BALANCED, FOCUS } BlinkPreset;

typedef struct {
    int work_minutes;
    int break_seconds;
    int snooze_minutes;
} BlinkDurations;

static inline BlinkDurations blink_preset(BlinkPreset preset) {
    switch (preset) {
    case GENTLE:
        return (BlinkDurations){15, 30, 5};
    case FOCUS:
        return (BlinkDurations){45, 45, 10};
    case BALANCED:
    default:
        return (BlinkDurations){20, 20, 5};
    }
}

#endif

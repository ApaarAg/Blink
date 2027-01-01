#ifndef BLINK_HYDRATION_STORE_H
#define BLINK_HYDRATION_STORE_H

#include "hydration.h"

char *hydration_default_path(void);
void hydration_load(Hydration *water, const char *path, int today);
bool hydration_save(const Hydration *water, const char *path);

#endif /* BLINK_HYDRATION_STORE_H */

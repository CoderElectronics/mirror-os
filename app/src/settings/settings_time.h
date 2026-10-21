#pragma once

#include <stdbool.h>

/* Time settings: set the clock's time and date on the external RTC, and 12 or 24 hour display. */
int settings_time(void);

/*
 * The user's 12/24 hour choice, saved in the config store ("time/hour24", 24 hour by default).
 * Anything that shows a time of day should follow it.
 */
bool settings_time_is_24h(void);

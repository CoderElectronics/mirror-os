#pragma once

#include <stdbool.h>

/*
 * Starts the sensing/ motion tracker: feeds it its clock from the external RTC and turns step
 * and sleep tracking on or off as the user last left them (saved in the config store, both are on
 * by default). Registered with the service registry, so it is started by services_init() and does
 * not need to be called directly.
 *
 * Requires the RTC, the sensors (sensing_init()) and the config store to be up first. Without a
 * config store the defaults are used and changes are not remembered.
 *
 * Tracking keeps running in the background whether or not the activity app is open, the app
 * just reads and toggles it.
 */

/* Returns 0 on success, a negative error otherwise. */
int activity_service_init(void);

/*
 * Turn tracking on or off and remember the choice across reboots. Returns 0 on success or the
 * motion tracker's error, in which case nothing is saved. A failure to save is only logged, the
 * tracking itself has changed.
 */
int activity_service_set_steps_enabled(bool enabled);
int activity_service_set_sleep_enabled(bool enabled);

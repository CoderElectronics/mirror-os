#pragma once

/*
 * Starts the sensing/ motion tracker: feeds it its clock from the external RTC and turns step
 * and sleep tracking on. Registered with the service registry, so it is started by
 * services_init() and does not need to be called directly.
 *
 * Requires the RTC and the sensors (sensing_init()) to be up first.
 *
 * Tracking keeps running in the background whether or not the activity app is open, the app
 * just reads and toggles it.
 */

/* Returns 0 on success, a negative error otherwise. */
int activity_service_init(void);

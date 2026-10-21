#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Countdown timers and daily alarms that signal with the haptic motor. Registered with the
 * service registry, so it is started by services_init() and keeps running whether or not the
 * Timers app is open.
 *
 * Power: while nothing is ringing the service thread sleeps on EVT_RTC_MINUTE, the RTC's once a
 * minute tick, so it adds no wake-ups of its own. With no active entries a tick does nothing, with
 * entries it does one clock read and a comparison per entry.
 *
 * When something goes off it plays a haptic ramp (clicks getting stronger, then a buzz) every
 * TIMERS_RING_PERIOD_MS until any button is pressed, the Timers app is opened, or
 * TIMERS_RING_TIMEOUT_S passes. The button press is not swallowed, the UI sees it too. Only
 * while ringing does the CPU wake once a second.
 *
 * Resolution is one minute. A timer fires on the minute tick nearest to its end time, so up to
 * 30 s early or late. An alarm fires on the tick of its minute.
 *
 * Entries live in RAM only and are lost on reboot. They are compared against the RTC's wall clock
 * time, so they need the clock to have been set.
 */

#define TIMERS_MAX 8

/* longest timer, 23 h 59 min, what the time editor can enter */
#define TIMERS_MAX_MINUTES 1439

/* time between ramps while ringing, and when it gives up if nobody presses a button */
#define TIMERS_RING_PERIOD_MS 1200
#define TIMERS_RING_TIMEOUT_S 120

enum timers_kind {
    TIMERS_KIND_TIMER,
    TIMERS_KIND_ALARM,
};

struct timers_info {
    enum timers_kind kind;
    bool enabled;
    uint8_t hour;   /* clock time it goes off at */
    uint8_t minute;
    uint32_t minutes_left; /* until it goes off, 0 when disabled */
};

/* Each add returns the slot (0..TIMERS_MAX-1), -ENOSPC if full, -ENODATA if the RTC has no time,
 * -EINVAL for a bad argument. A timer is removed when it goes off, an alarm repeats daily. */
int timers_service_add_timer(uint16_t minutes);
int timers_service_add_alarm(uint8_t hour, uint8_t minute);

int timers_service_remove(int slot);

/* alarms only, re-enabling schedules the next occurrence */
int timers_service_set_enabled(int slot, bool enabled);

/* false if the slot is empty */
bool timers_service_get(int slot, struct timers_info *info);

bool timers_service_ringing(void);

/* stops ringing */
void timers_service_dismiss(void);

#include <errno.h>
#include <time.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/timeutil.h>

#include "timers_service.h"
#include "ext_rtc/ext_rtc_hal.h"
#include "haptics/haptics_hal.h"
#include "apps/service_registry.h"
#include "global_events.h"

LOG_MODULE_REGISTER(timers_service, LOG_LEVEL_INF);

#define MINUTES_PER_DAY 1440

#define ANY_BUTTON (EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK)

struct entry {
    bool used;
    bool enabled;
    enum timers_kind kind;
    uint8_t hour;
    uint8_t minute;
    uint32_t target_min; /* when it goes off, in minutes since the epoch of the RTC's wall clock */
};

static struct entry entries[TIMERS_MAX];
static K_MUTEX_DEFINE(lock);

static atomic_t ringing;

static K_THREAD_STACK_DEFINE(service_stack, 1280);
static struct k_thread service_thread;

/* clicks that get stronger, ending in a full buzz */
static const struct drv2605_rom_data ring_seq = {
    .library = DRV2605_LIBRARY_LRA,
    .trigger = DRV2605_MODE_INTERNAL_TRIGGER,
    .seq_regs = {
        3, DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(100),
        2, DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(100),
        1, DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(100),
        14, 0,
    },
};

/* seconds on the RTC's wall clock, 0 if it has no valid time */
static int64_t rtc_now_s(void) {
    struct rtc_time time;

    if (!ext_rtc_get_time(&time)) {
        return 0;
    }

    return timeutil_timegm64(rtc_time_to_tm(&time));
}

/* next time the clock reads hour:minute, strictly after now_min */
static uint32_t next_alarm_target(uint8_t hour, uint8_t minute, uint32_t now_min) {
    uint32_t target = now_min - (now_min % MINUTES_PER_DAY) + hour * 60 + minute;

    if (target <= now_min) {
        target += MINUTES_PER_DAY;
    }
    return target;
}

/* Fire whatever is due, returns true if something went off. Called once a minute. */
static bool check_due(void) {
    k_mutex_lock(&lock, K_FOREVER);

    bool any_active = false;
    for (int i = 0; i < TIMERS_MAX; i++) {
        any_active |= entries[i].used && entries[i].enabled;
    }

    /* the clock is only read when there is something to check */
    int64_t now_s = any_active ? rtc_now_s() : 0;
    bool fired = false;

    if (now_s != 0) {
        uint32_t now_min = now_s / 60;

        for (int i = 0; i < TIMERS_MAX; i++) {
            struct entry *e = &entries[i];

            if (!e->used || !e->enabled || e->target_min > now_min) {
                continue;
            }

            fired = true;
            if (e->kind == TIMERS_KIND_TIMER) {
                e->used = false;
            } else {
                e->target_min = next_alarm_target(e->hour, e->minute, now_min);
            }
        }
    }

    k_mutex_unlock(&lock);
    return fired;
}

/*
 * Sleeps until the RTC's minute tick. While something is ringing it also listens for any button
 * press and wakes every RING_PERIOD_MS to play the next ramp. k_event_wait_safe() clears only the
 * events it received, and an event post wakes every waiter, so the UI still gets its own copy of
 * the minute tick and the button press.
 */
static void service_thread_fn(void *a, void *b, void *c) {
    int64_t ring_started_ms = 0;

    while (1) {
        bool is_ringing = atomic_get(&ringing) != 0;
        uint32_t mask = EVT_RTC_MINUTE | (is_ringing ? ANY_BUTTON : 0);

        uint32_t events = k_event_wait_safe(&global_events, mask, false,
                                            is_ringing ? K_MSEC(TIMERS_RING_PERIOD_MS) : K_FOREVER);

        if (events & EVT_RTC_MINUTE) {
            if (check_due()) {
                LOG_INF("timer or alarm went off");

                /* a press from before it went off should not silence it right away */
                k_event_clear(&global_events, ANY_BUTTON);
                ring_started_ms = k_uptime_get();
                atomic_set(&ringing, 1);
                haptics_play(&ring_seq);
                continue;
            }
        }

        if (!is_ringing) {
            continue;
        }

        if (events & ANY_BUTTON) {
            atomic_set(&ringing, 0);
        } else if (k_uptime_get() - ring_started_ms >= TIMERS_RING_TIMEOUT_S * 1000) {
            LOG_INF("nobody dismissed it, giving up");
            atomic_set(&ringing, 0);
        } else if (!events) {
            haptics_play(&ring_seq);
        }
    }
}

static int add_entry(enum timers_kind kind, uint8_t hour, uint8_t minute, uint32_t target_min) {
    int slot = -ENOSPC;

    k_mutex_lock(&lock, K_FOREVER);

    for (int i = 0; i < TIMERS_MAX; i++) {
        if (!entries[i].used) {
            entries[i] = (struct entry){
                .used = true,
                .enabled = true,
                .kind = kind,
                .hour = hour,
                .minute = minute,
                .target_min = target_min,
            };
            slot = i;
            break;
        }
    }

    k_mutex_unlock(&lock);
    return slot;
}

int timers_service_add_timer(uint16_t minutes) {
    if (minutes == 0 || minutes > TIMERS_MAX_MINUTES) {
        return -EINVAL;
    }

    int64_t now_s = rtc_now_s();
    if (now_s == 0) {
        return -ENODATA;
    }

    /* the nearest minute boundary to the end time, but never the minute that is already running */
    uint32_t now_min = now_s / 60;
    uint32_t target = (now_s + (int64_t)minutes * 60 + 30) / 60;
    if (target <= now_min) {
        target = now_min + 1;
    }

    time_t t = (time_t)target * 60;
    struct tm tm;
    gmtime_r(&t, &tm);

    return add_entry(TIMERS_KIND_TIMER, tm.tm_hour, tm.tm_min, target);
}

int timers_service_add_alarm(uint8_t hour, uint8_t minute) {
    if (hour > 23 || minute > 59) {
        return -EINVAL;
    }

    int64_t now_s = rtc_now_s();
    if (now_s == 0) {
        return -ENODATA;
    }

    return add_entry(TIMERS_KIND_ALARM, hour, minute,
                     next_alarm_target(hour, minute, now_s / 60));
}

int timers_service_remove(int slot) {
    if (slot < 0 || slot >= TIMERS_MAX) {
        return -EINVAL;
    }

    k_mutex_lock(&lock, K_FOREVER);
    entries[slot].used = false;
    k_mutex_unlock(&lock);
    return 0;
}

int timers_service_set_enabled(int slot, bool enabled) {
    if (slot < 0 || slot >= TIMERS_MAX) {
        return -EINVAL;
    }

    int ret = 0;

    k_mutex_lock(&lock, K_FOREVER);

    struct entry *e = &entries[slot];
    if (!e->used || e->kind != TIMERS_KIND_ALARM) {
        ret = -EINVAL;
    } else if (e->enabled != enabled) {
        int64_t now_s = rtc_now_s();

        if (enabled && now_s == 0) {
            ret = -ENODATA;
        } else {
            e->enabled = enabled;
            if (enabled) {
                e->target_min = next_alarm_target(e->hour, e->minute, now_s / 60);
            }
        }
    }

    k_mutex_unlock(&lock);
    return ret;
}

bool timers_service_get(int slot, struct timers_info *info) {
    if (slot < 0 || slot >= TIMERS_MAX || !info) {
        return false;
    }

    bool used;
    int64_t now_s = rtc_now_s();

    k_mutex_lock(&lock, K_FOREVER);

    const struct entry *e = &entries[slot];
    used = e->used;
    if (used) {
        uint32_t now_min = now_s / 60;

        info->kind = e->kind;
        info->enabled = e->enabled;
        info->hour = e->hour;
        info->minute = e->minute;
        info->minutes_left = (e->enabled && e->target_min > now_min) ? e->target_min - now_min : 0;
    }

    k_mutex_unlock(&lock);
    return used;
}

bool timers_service_ringing(void) {
    return atomic_get(&ringing) != 0;
}

void timers_service_dismiss(void) {
    atomic_set(&ringing, 0);
}

int timers_service_init(void) {
    k_thread_create(&service_thread, service_stack, K_THREAD_STACK_SIZEOF(service_stack),
                    service_thread_fn, NULL, NULL, NULL, K_PRIO_PREEMPT(8), 0, K_NO_WAIT);
    k_thread_name_set(&service_thread, "timers");

    LOG_INF("timers service init done");
    return 0;
}

SERVICE_REGISTER(timers, "timers", timers_service_init);

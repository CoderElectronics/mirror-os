#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/timeutil.h>

#include "settings_time.h"
#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "ext_rtc/ext_rtc_hal.h"
#include "haptics/haptics_hal.h"
#include "settings/config_store.h"

LOG_MODULE_REGISTER(settings_time, LOG_LEVEL_INF);

#define CONFIG_KEY_HOUR24 "time/hour24"

struct clock_fields {
    int day, month, year; /* month is 1-12 */
    int hour, minute;
};

/*
 * The pickers start from the clock's current time, or the time this firmware was built if the clock
 * has never been set. __DATE__ is "Mmm dd yyyy" (day padded with a space) and __TIME__ is
 * "hh:mm:ss".
 */
static void build_time_fields(struct clock_fields *c) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *date = __DATE__;
    const char *time = __TIME__;

    c->month = 1;
    for (int i = 0; i < 12; i++) {
        if (strncmp(date, &months[i * 3], 3) == 0) {
            c->month = i + 1;
            break;
        }
    }

    c->day = atoi(&date[4]);
    c->year = atoi(&date[7]);
    c->hour = atoi(&time[0]);
    c->minute = atoi(&time[3]);
}

static void read_clock(struct clock_fields *c) {
    struct rtc_time now;

    if (ext_rtc_get_time(&now)) {
        *c = (struct clock_fields){
            .day = now.tm_mday,
            .month = now.tm_mon + 1,
            .year = now.tm_year + 1900,
            .hour = now.tm_hour,
            .minute = now.tm_min,
        };
    } else {
        build_time_fields(c);
    }

    /* the date picker only covers 2000 to 2099, which is also all the RTC can hold */
    c->year = CLAMP(c->year, 2000, 2099);
}

static bool write_clock(const struct clock_fields *c) {
    struct tm tm = {
        .tm_year = c->year - 1900,
        .tm_mon = c->month - 1,
        .tm_mday = c->day,
        .tm_hour = c->hour,
        .tm_min = c->minute,
    };

    /* normalising through time_t fills in the weekday, which the RTC driver requires */
    time_t t = timeutil_timegm(&tm);
    gmtime_r(&t, &tm);

    struct rtc_time time = {
        .tm_sec = 0,
        .tm_min = tm.tm_min,
        .tm_hour = tm.tm_hour,
        .tm_mday = tm.tm_mday,
        .tm_mon = tm.tm_mon,
        .tm_year = tm.tm_year,
        .tm_wday = tm.tm_wday,
        .tm_yday = -1,
        .tm_isdst = -1,
        .tm_nsec = 0,
    };

    return ext_rtc_set_time(&time);
}

static void report_result(bool ok) {
    if (!ok) {
        LOG_ERR("could not set the clock");
        struct drv2605_rom_data back_seq = haptics_effect_single(88);
        haptics_play(&back_seq);
    }
}

static int set_time(void) {
    struct clock_fields c;

    read_clock(&c);
    if (layouts_time_picker("Set time", ICON_CLOCK, false, &c.hour, &c.minute)) {
        report_result(write_clock(&c));
    }
    return 0;
}

static int set_date(void) {
    struct clock_fields c;

    read_clock(&c);
    if (layouts_date_picker("Set date", ICON_CALENDAR, &c.day, &c.month, &c.year)) {
        report_result(write_clock(&c));
    }
    return 0;
}

bool settings_time_is_24h(void) {
    return config_store_get_bool_or(config_store_handle(), CONFIG_KEY_HOUR24, true);
}

/* pick 24 or 12 hour display */
static int set_format(void) {
    static const char *const labels[] = { "24 hour", "12 hour" };

    int selection = layouts_option_picker("Time format", ICON_CLOCK, labels, ARRAY_SIZE(labels),
                                          settings_time_is_24h() ? 0 : 1);
    if (selection < 0) {
        return 0; /* backed out */
    }

    int ret = config_store_set_bool(config_store_handle(), CONFIG_KEY_HOUR24, selection == 0);
    if (ret < 0) {
        LOG_ERR("could not save the time format (%d)", ret);
        struct drv2605_rom_data back_seq = haptics_effect_single(88);
        haptics_play(&back_seq);
    }
    return 0;
}

static layouts_menu_item_t settings_time_items[] = {
    {.text = "Set time",    .icon = ICON_CLOCK,    .action_ptr = set_time,   .has_action_ptr = true},
    {.text = "Set date",    .icon = ICON_CALENDAR, .action_ptr = set_date,   .has_action_ptr = true},
    {.text = "Time format", .icon = ICON_WATCH,    .action_ptr = set_format, .has_action_ptr = true},
};

int settings_time(void) {
    /* each action returns to this menu until the user backs out of it */
    while (layouts_menu_scroll("Time", ICON_CLOCK, &Org_01, settings_time_items,
                               ARRAY_SIZE(settings_time_items)) != -1) {
    }

    return 0;
}

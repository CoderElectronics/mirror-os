#pragma once

#include <zephyr/device.h>
#include <zephyr/drivers/rtc.h>

const struct device *ext_rtc_init(void);
const struct device *ext_rtc_handle(void);

bool ext_rtc_has_time(void);
bool ext_rtc_set_minute_interrupt(void);
bool ext_rtc_set_alarm(struct rtc_time *time, rtc_alarm_callback callback, void *user_data);
bool ext_rtc_remove_alarm(void);
bool ext_rtc_set_time(const struct rtc_time *time);
bool ext_rtc_get_time(struct rtc_time *time);

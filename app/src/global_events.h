#pragma once
#include <zephyr/kernel.h>

/**
 * global event bus that can be subscribed or pushed to from any module/thread. keepin it lightweight...
 */
extern struct k_event global_events;

/* input_hal.c */
#define EVT_BTN_UP      BIT(0)
#define EVT_BTN_DOWN    BIT(1)
#define EVT_BTN_BACK    BIT(2)
#define EVT_BTN_SELECT  BIT(3)

/* ext_rtc_hal.c */
#define EVT_RTC_MINUTE    BIT(4)

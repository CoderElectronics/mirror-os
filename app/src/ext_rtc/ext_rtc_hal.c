#include "ext_rtc_hal.h"
#include "global_events.h"
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/drivers/i2c.h>

LOG_MODULE_REGISTER(ext_rtc, LOG_LEVEL_INF);

/* RV-3028 Control 1 Register (0Fh) and USEL bit (Bit 4) */
#define RV3028_REG_CONTROL1 0x0F
#define RV3028_CONTROL1_USEL BIT(4)

static const struct device *ext_rtc_dev = NULL;

static void ext_rtc_minute_isr(const struct device *dev, void *user_data) {
    k_event_post(&global_events, EVT_RTC_MINUTE);
}

/* Extract the raw I2C specification from the Devicetree node */
static const struct i2c_dt_spec rv3028_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(rv3028));

const struct device *ext_rtc_init(void) {
    /* The RTC functionality is a child node of the RV3028 MFD parent */
    ext_rtc_dev = DEVICE_DT_GET(DT_NODELABEL(rv3028_rtc));

	if (!ext_rtc_dev) {
		LOG_ERR("RV3028 not found");
		return NULL;
	} else if (!device_is_ready(ext_rtc_dev)) {
		LOG_ERR("RV3028 not ready");
		return NULL;
	}

    int ret = rtc_update_set_callback(ext_rtc_dev, ext_rtc_minute_isr, NULL);
    if (ret != 0) {
        LOG_ERR("RV3028 update cb err (%d)", ret);
        return NULL;
    }

    /* Must come after rtc_update_set_callback(): the driver resets USEL to
     * seconds-update when registering the callback. */
    if (!ext_rtc_set_minute_interrupt()) {
    	LOG_ERR("RV3028 min int err");
    	return NULL;
    }

    LOG_INF("RTC init done");
    return ext_rtc_dev;
}

const struct device *ext_rtc_handle(void) {
    return ext_rtc_dev;
}

bool ext_rtc_set_minute_interrupt(void) {
    if (!i2c_is_ready_dt(&rv3028_i2c)) {
        LOG_ERR("i2c not ready");
        return false;
    }

    int ret = i2c_reg_update_byte_dt(&rv3028_i2c,
                                     RV3028_REG_CONTROL1,
                                     RV3028_CONTROL1_USEL,
                                     RV3028_CONTROL1_USEL);

    if (ret != 0) {
        LOG_ERR("int set err (%d)", ret);
        return false;
    }

    return true;
}

bool ext_rtc_set_alarm(struct rtc_time *time, rtc_alarm_callback callback, void *user_data) {
    if (!ext_rtc_dev) return false;

    int ret = rtc_alarm_set_time(ext_rtc_dev, 0, RTC_ALARM_TIME_MASK_HOUR | RTC_ALARM_TIME_MASK_MINUTE, time);
    if (ret != 0) {
        LOG_ERR("alarm set err %d", ret);
        return false;
    }

    ret = rtc_alarm_set_callback(ext_rtc_dev, 0, callback, user_data);
    if (ret != 0) {
        LOG_ERR("alarm cb err %d", ret);
        return false;
    }

    return true;
}

bool ext_rtc_remove_alarm(void) {
    if (!ext_rtc_dev) return false;

    int ret = rtc_alarm_set_callback(ext_rtc_dev, 0, NULL, NULL);
    if (ret != 0) {
        LOG_ERR("alarm remove err %d", ret);
        return false;
    }

    return true;
}

bool ext_rtc_has_time(void) {
    if (!ext_rtc_dev) return false;

    int ret = rtc_get_time(ext_rtc_dev, NULL);
	return ret != -ENODATA;
}

bool ext_rtc_set_time(const struct rtc_time *time) {
    if (!ext_rtc_dev) return false;

    int ret = rtc_set_time(ext_rtc_dev, time);
    if (ret != 0) {
        LOG_ERR("set failed %d", ret);
        return false;
    }

    return true;
}

bool ext_rtc_get_time(struct rtc_time *time) {
    if (!ext_rtc_dev) return false;

    int ret = rtc_get_time(ext_rtc_dev, time);
    if (ret != 0) {
        LOG_ERR("get failed %d", ret);
        return false;
    }

    return true;
}

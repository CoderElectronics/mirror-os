#include <zephyr/kernel.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/timeutil.h>

#include "activity_service.h"
#include "ext_rtc/ext_rtc_hal.h"
#include "sensing/motion_tracker.h"
#include "apps/service_registry.h"

LOG_MODULE_REGISTER(activity_service, LOG_LEVEL_INF);

/*
 * The RTC holds the wall clock time the user set, so this is "seconds since the epoch" of that
 * wall clock rather than true UTC. That is all the sleep tracker needs: it only compares times
 * and the activity page converts back the same way, so times show up as the RTC's local time.
 * Returns 0 if the RTC has no valid time.
 */
static kalg_time_t rtc_now(void) {
    struct rtc_time time;

    if (!ext_rtc_get_time(&time)) {
        return 0;
    }

    return timeutil_timegm64(rtc_time_to_tm(&time));
}

static void on_sleep_session(void *ctx, sleep_session_type_t type, kalg_time_t start_utc,
                             uint32_t duration_s, bool ongoing, bool deleted) {
    if (ongoing && !deleted) {
        return;
    }

    LOG_INF("%s session %s: start %lld, %u min",
            type == SLEEP_SESSION_DEEP ? "deep sleep" : "sleep",
            deleted ? "rejected" : "ended", (long long)start_utc, duration_s / 60);
}

int activity_service_init(void) {
    const struct motion_tracker_config config = {
        .utc_now = rtc_now,
        .sleep_cb = on_sleep_session,
    };

    int ret = motion_tracker_init(&config);
    if (ret < 0) {
        LOG_ERR("motion tracker init err %d", ret);
        return ret;
    }

    ret = motion_tracker_set_steps_enabled(true);
    if (ret < 0) {
        LOG_ERR("step tracking enable err %d", ret);
        return ret;
    }

    /* sleep tracking needs a valid clock, otherwise leave it off until the user can enable it */
    if (rtc_now() != 0) {
        ret = motion_tracker_set_sleep_enabled(true);
        if (ret < 0) {
            LOG_ERR("sleep tracking enable err %d", ret);
        }
    } else {
        LOG_WRN("rtc has no time, sleep tracking left off");
    }

    LOG_INF("activity service init done");
    return 0;
}

/* needs the RTC and sensors up first, main() brings the hardware up before services_init() */
SERVICE_REGISTER(activity, "activity", activity_service_init);

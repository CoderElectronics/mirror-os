#include "haptics_hal.h"
#include <zephyr/logging/log.h>
#include <zephyr/drivers/haptics.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/pm/device.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(haptics, LOG_LEVEL_INF);

/* GO register, bit 0 stays set while an internally triggered sequence is playing */
#define DRV2605_REG_GO 0x0C
#define DRV2605_GO     BIT(0)

/*
 * How often to check whether an effect has finished so the chip can go back to standby. The
 * longest ROM effects run around a second, short clicks are done within the first check.
 */
#define HAPTICS_IDLE_POLL_MS 100

static const struct device *haptics_dev = NULL;
static const struct i2c_dt_spec haptics_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(drv2605l));

/* the UI thread and background services (timers) both play effects */
static K_MUTEX_DEFINE(haptics_lock);

/*
 * Idle power: the driver leaves the DRV2605L in its ready state after init (STANDBY = 0), which
 * draws about 0.5 mA, against a few uA in standby. Standby is set through the driver's PM hook
 * whenever no effect is playing, and cleared again just before the next one starts.
 */
static struct k_work_delayable standby_work;

static void haptics_set_standby(bool standby) {
    int ret = pm_device_action_run(haptics_dev,
                                   standby ? PM_DEVICE_ACTION_SUSPEND : PM_DEVICE_ACTION_RESUME);

    if (ret < 0 && ret != -EALREADY) {
        LOG_WRN("DRV2605 %s fail %d", standby ? "standby" : "wake", ret);
    }
}

/* system workqueue: back to standby once the GO bit has cleared */
static void standby_handler(struct k_work *work) {
    uint8_t go = 0;

    k_mutex_lock(&haptics_lock, K_FOREVER);

    /* a failed read still goes to standby, better to cut an effect short than to idle at 0.5 mA */
    if (i2c_reg_read_byte_dt(&haptics_i2c, DRV2605_REG_GO, &go) == 0 && (go & DRV2605_GO)) {
        k_work_reschedule(&standby_work, K_MSEC(HAPTICS_IDLE_POLL_MS));
    } else {
        haptics_set_standby(true);
    }

    k_mutex_unlock(&haptics_lock);
}

/* init the haptics driver IC */
const struct device *haptics_init(void) {
    haptics_dev = DEVICE_DT_GET(DT_NODELABEL(drv2605l));

	if (!haptics_dev) {
		LOG_ERR("DRV2605 not found");
		return NULL;
	} else if (!device_is_ready(haptics_dev)) {
		LOG_ERR("DRV2605 not ready");
		return NULL;
	}

    k_work_init_delayable(&standby_work, standby_handler);

    k_mutex_lock(&haptics_lock, K_FOREVER);
    haptics_set_standby(true);
    k_mutex_unlock(&haptics_lock);

    LOG_INF("Haptics init done");
    return haptics_dev;
}

const struct device *haptics_handle(void) {
    return haptics_dev;
}

/* load and play a haptic effect from a ROM data structure */
int haptics_play(const struct drv2605_rom_data *effect) {
    union drv2605_config_data config_data = {};
    config_data.rom_data = (struct drv2605_rom_data *)effect;

    int ret = 0;

    k_mutex_lock(&haptics_lock, K_FOREVER);

    /* not _sync, the handler may be waiting on the lock we hold; a late run just reschedules */
    k_work_cancel_delayable(&standby_work);
    haptics_set_standby(false);

	ret = drv2605_haptic_config(haptics_dev, DRV2605_HAPTICS_SOURCE_ROM, &config_data);
	if (ret < 0) {
		LOG_ERR("DRV2605 ROM conf fail");
		goto out;
	}

	ret = haptics_start_output(haptics_dev);
	if (ret < 0) {
	    LOG_ERR("DRV2605 event start fail");
	}

out:
    /* standby again once the effect is over (or right away if it never started) */
    k_work_reschedule(&standby_work, K_MSEC(HAPTICS_IDLE_POLL_MS));
    k_mutex_unlock(&haptics_lock);
	return ret;
}

struct drv2605_rom_data haptics_effect_single(uint8_t num) {
	return (struct drv2605_rom_data){
		.library = DRV2605_LIBRARY_LRA,
		.trigger = DRV2605_MODE_INTERNAL_TRIGGER,
		.seq_regs[0] = num,
		.seq_regs[1] = 0,
	};
}

/* can pre-define more here */

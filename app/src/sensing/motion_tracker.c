#include "motion_tracker.h"
#include "sensing_hal.h"
#include "step/step_algo.h"
#include <zephyr/kernel.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <lsm6dso_reg.h>

LOG_MODULE_REGISTER(motion_tracker, LOG_LEVEL_INF);

/* The accelerometer ODR step closest to the 25 Hz the algorithms were tuned for. */
#define IMU_ODR_HZ 26

#define FIFO_WORD_BYTES 7  /* 1 tag byte + 6 data bytes */
#define FIFO_READ_WORDS 32 /* words per I2C burst */
#define FIFO_MAX_BURSTS 32 /* upper bound for one drain, 32 * 32 words > the 512 word FIFO */
#define FIFO_NEAR_FULL  500

static const struct i2c_dt_spec imu_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(lsm6dso));
static stmdev_ctx_t imu_ctx;

static struct motion_tracker_config cfg;
static struct sleep_algo_params sleep_params;
static struct motion_axis_map axis_map;
static bool initialised = false;

static struct kalg_motion motion;
static struct step_algo step_st;
static struct sleep_algo sleep_st;

static struct k_work_delayable poll_work;
static K_MUTEX_DEFINE(lock);

static atomic_t total_steps = ATOMIC_INIT(0);
static bool steps_on = false;
static bool sleep_on = false;
static bool sensor_on = false;

static uint8_t decimate = 0;
static uint8_t epochs_in_minute = 0;

static uint8_t fifo_buf[FIFO_READ_WORDS * FIFO_WORD_BYTES];

/* accelerometer configuration to restore when tracking stops */
static struct {
    lsm6dso_odr_xl_t odr;
    lsm6dso_fs_xl_t fs;
    lsm6dso_xl_hm_mode_t pm;
    lsm6dso_bdr_xl_t bdr;
    lsm6dso_fifo_mode_t fifo_mode;
} saved;

static int32_t imu_write(void *handle, uint8_t reg, const uint8_t *data, uint16_t len) {
    return i2c_burst_write_dt((const struct i2c_dt_spec *)handle, reg, data, len);
}

static int32_t imu_read(void *handle, uint8_t reg, uint8_t *data, uint16_t len) {
    return i2c_burst_read_dt((const struct i2c_dt_spec *)handle, reg, data, len);
}

static void imu_delay(uint32_t ms) {
    k_msleep(ms);
}

/* ------------------------------------------------------------------------------------------ */
/* sample pipeline */

static void on_epoch(void) {
    if (steps_on) {
        /* destroys motion.accel, nothing else needs the raw samples */
        uint16_t steps = step_algo_process_epoch(&step_st, &motion);
        atomic_add(&total_steps, steps);
    }

    if (++epochs_in_minute >= KALG_EPOCHS_PER_MINUTE) {
        epochs_in_minute = 0;

        /* always close the minute so the accumulators do not grow while only counting steps */
        uint16_t vmc;
        uint8_t orientation;
        kalg_motion_minute_stats(&motion, &vmc, &orientation);

        if (sleep_on) {
            sleep_algo_update(&sleep_st, cfg.utc_now(), vmc, orientation, false, cfg.sleep_cb,
                              cfg.sleep_cb_ctx);
        }
    }
}

static void on_sample(const int16_t raw[3]) {
    /* ODR is 26 Hz and the algorithms want 25 Hz, so drop every 26th sample */
    if (++decimate >= IMU_ODR_HZ) {
        decimate = 0;
        return;
    }

    int16_t v[3];
    for (int axis = 0; axis < 3; axis++) {
        int32_t r = (int32_t)raw[axis_map.src[axis]] * axis_map.sign[axis];

        /*
         * +-4 g full scale (value 0 on the LSM6DSO32) is 0.122 mg/LSB, the algorithms use
         * 1/125 g per count: counts = raw * 4 g * 125 / 32768 = raw * 125 / 8192
         */
        v[axis] = (int16_t)((r * 125 + 4096) >> 13);
    }

    if (kalg_motion_push(&motion, v[0], v[1], v[2])) {
        on_epoch();
    }
}

static void drain_fifo(void) {
    for (int burst = 0; burst < FIFO_MAX_BURSTS; burst++) {
        uint16_t level;
        if (lsm6dso_fifo_data_level_get(&imu_ctx, &level) != 0) {
            LOG_ERR("fifo level read fail");
            return;
        }
        if (level == 0) {
            return;
        }
        if (level >= FIFO_NEAR_FULL) {
            LOG_WRN("fifo near full (%u), samples may have been lost", level);
        }

        uint16_t words = KALG_MIN(level, FIFO_READ_WORDS);

        /* reading from the tag register wraps back to it after each word, so one burst
         * returns many complete words */
        if (i2c_burst_read_dt(&imu_i2c, LSM6DSO_FIFO_DATA_OUT_TAG, fifo_buf,
                              words * FIFO_WORD_BYTES) != 0) {
            LOG_ERR("fifo read fail");
            return;
        }

        for (uint16_t i = 0; i < words; i++) {
            const uint8_t *word = &fifo_buf[i * FIFO_WORD_BYTES];

            if ((word[0] >> 3) != LSM6DSO_XL_NC_TAG) {
                continue;
            }

            int16_t raw[3] = {
                (int16_t)sys_get_le16(&word[1]),
                (int16_t)sys_get_le16(&word[3]),
                (int16_t)sys_get_le16(&word[5]),
            };
            on_sample(raw);
        }
    }
}

static void poll_handler(struct k_work *work) {
    k_mutex_lock(&lock, K_FOREVER);

    if (sensor_on) {
        drain_fifo();
        k_work_reschedule(&poll_work, K_MSEC(MOTION_POLL_PERIOD_MS));
    }

    k_mutex_unlock(&lock);
}

/* ------------------------------------------------------------------------------------------ */
/* sensor control */

static int sensor_start(void) {
    int32_t ret = 0;

    ret |= lsm6dso_xl_data_rate_get(&imu_ctx, &saved.odr);
    ret |= lsm6dso_xl_full_scale_get(&imu_ctx, &saved.fs);
    ret |= lsm6dso_xl_power_mode_get(&imu_ctx, &saved.pm);
    ret |= lsm6dso_fifo_xl_batch_get(&imu_ctx, &saved.bdr);
    ret |= lsm6dso_fifo_mode_get(&imu_ctx, &saved.fifo_mode);
    if (ret) {
        LOG_ERR("imu config read fail");
        return -EIO;
    }

    ret |= lsm6dso_xl_data_rate_set(&imu_ctx, LSM6DSO_XL_ODR_OFF);
    ret |= lsm6dso_fifo_mode_set(&imu_ctx, LSM6DSO_BYPASS_MODE); /* also empties the FIFO */
    ret |= lsm6dso_xl_power_mode_set(&imu_ctx, LSM6DSO_LOW_NORMAL_POWER_MD);
    /* value 0 is +-2 g on the LSM6DSO but +-4 g on the LSM6DSO32 */
    ret |= lsm6dso_xl_full_scale_set(&imu_ctx, LSM6DSO_2g);
    ret |= lsm6dso_fifo_xl_batch_set(&imu_ctx, LSM6DSO_XL_BATCHED_AT_26Hz);
    ret |= lsm6dso_xl_data_rate_set(&imu_ctx, LSM6DSO_XL_ODR_26Hz);
    ret |= lsm6dso_fifo_mode_set(&imu_ctx, LSM6DSO_STREAM_MODE);
    if (ret) {
        LOG_ERR("imu config write fail");
        return -EIO;
    }

    kalg_motion_init(&motion);
    decimate = 0;
    epochs_in_minute = 0;
    sensor_on = true;
    k_work_reschedule(&poll_work, K_MSEC(MOTION_POLL_PERIOD_MS));

    LOG_INF("motion tracking started");
    return 0;
}

static void sensor_stop(void) {
    sensor_on = false;
    /* not _sync, the handler may be waiting on the lock we hold, it checks sensor_on itself */
    k_work_cancel_delayable(&poll_work);

    int32_t ret = 0;
    ret |= lsm6dso_xl_data_rate_set(&imu_ctx, LSM6DSO_XL_ODR_OFF);
    ret |= lsm6dso_fifo_mode_set(&imu_ctx, LSM6DSO_BYPASS_MODE);
    ret |= lsm6dso_fifo_xl_batch_set(&imu_ctx, saved.bdr);
    ret |= lsm6dso_xl_power_mode_set(&imu_ctx, saved.pm);
    ret |= lsm6dso_xl_full_scale_set(&imu_ctx, saved.fs);
    ret |= lsm6dso_xl_data_rate_set(&imu_ctx, saved.odr);
    ret |= lsm6dso_fifo_mode_set(&imu_ctx, saved.fifo_mode);
    if (ret) {
        LOG_ERR("imu config restore fail");
    }

    LOG_INF("motion tracking stopped");
}

/* run or stop the sensor depending on whether anything needs it */
static int sensor_update(void) {
    bool wanted = steps_on || sleep_on;

    if (wanted && !sensor_on) {
        return sensor_start();
    }
    if (!wanted && sensor_on) {
        sensor_stop();
    }
    return 0;
}

/* ------------------------------------------------------------------------------------------ */
/* public api */

int motion_tracker_init(const struct motion_tracker_config *config) {
    if (!config) {
        return -EINVAL;
    }

    const struct sensing_hal_device *sensors = sensing_handle();
    if (!device_is_ready(sensors->imu) || !i2c_is_ready_dt(&imu_i2c)) {
        LOG_ERR("imu not ready, call sensing_init first");
        return -ENODEV;
    }

    imu_ctx = (stmdev_ctx_t){
        .write_reg = imu_write,
        .read_reg = imu_read,
        .mdelay = imu_delay,
        .handle = (void *)&imu_i2c,
    };

    uint8_t id = 0;
    if (lsm6dso_device_id_get(&imu_ctx, &id) != 0 || id != LSM6DSO_ID) {
        LOG_ERR("unexpected imu id 0x%02x", id);
        return -ENODEV;
    }

    static const struct motion_axis_map identity = {
        .src = {0, 1, 2},
        .sign = {1, 1, 1},
    };
    const struct motion_axis_map *map = config->axis_map ? config->axis_map : &identity;
    for (int i = 0; i < 3; i++) {
        if (map->src[i] > 2 || (map->sign[i] != 1 && map->sign[i] != -1)) {
            return -EINVAL;
        }
    }

    k_mutex_lock(&lock, K_FOREVER);

    cfg = *config;
    axis_map = *map;
    if (config->sleep_params) {
        sleep_params = *config->sleep_params;
    } else {
        sleep_algo_default_params(&sleep_params);
    }

    k_work_init_delayable(&poll_work, poll_handler);
    kalg_motion_init(&motion);
    step_algo_init(&step_st);
    sleep_algo_init(&sleep_st, &sleep_params);
    atomic_set(&total_steps, 0);
    steps_on = false;
    sleep_on = false;
    sensor_on = false;
    initialised = true;

    k_mutex_unlock(&lock);

    LOG_INF("motion tracker init done");
    return 0;
}

int motion_tracker_set_steps_enabled(bool enabled) {
    if (!initialised) {
        return -ENODEV;
    }

    int ret = 0;
    k_mutex_lock(&lock, K_FOREVER);

    if (enabled != steps_on) {
        steps_on = enabled;
        if (enabled) {
            step_algo_init(&step_st);
        }

        ret = sensor_update();
        if (ret < 0) {
            steps_on = false;
        }
    }

    k_mutex_unlock(&lock);
    return ret;
}

int motion_tracker_set_sleep_enabled(bool enabled) {
    if (!initialised) {
        return -ENODEV;
    }
    if (enabled && !cfg.utc_now) {
        return -ENOTSUP;
    }

    int ret = 0;
    k_mutex_lock(&lock, K_FOREVER);

    if (enabled != sleep_on) {
        if (enabled) {
            sleep_algo_init(&sleep_st, &sleep_params);
            sleep_on = true;
            ret = sensor_update();
            if (ret < 0) {
                sleep_on = false;
            }
        } else {
            /* end (and validate) any session in progress before we stop watching */
            sleep_algo_update(&sleep_st, cfg.utc_now(), 0, 0, true, cfg.sleep_cb, cfg.sleep_cb_ctx);
            sleep_on = false;
            ret = sensor_update();
        }
    }

    k_mutex_unlock(&lock);
    return ret;
}

bool motion_tracker_steps_enabled(void) {
    return steps_on;
}

bool motion_tracker_sleep_enabled(void) {
    return sleep_on;
}

uint32_t motion_tracker_get_steps(void) {
    return (uint32_t)atomic_get(&total_steps);
}

void motion_tracker_reset_steps(void) {
    atomic_set(&total_steps, 0);
}

void motion_tracker_get_sleep_stats(struct sleep_stats *stats) {
    k_mutex_lock(&lock, K_FOREVER);
    sleep_algo_get_stats(&sleep_st, stats);
    k_mutex_unlock(&lock);
}

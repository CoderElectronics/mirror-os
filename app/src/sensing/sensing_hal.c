#include "sensing_hal.h"
#include <zephyr/logging/log.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/bmp581_user.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <math.h>

#define STANDARD_SEA_LEVEL_PA 101325.0f

/* BMP581 ODR_CONFIG register, bit 7 DEEP_DIS: 0 enables deep standby while in standby mode */
#define BMP581_REG_ODR_CONFIG 0x37
#define BMP581_DEEP_DIS       BIT(7)

/*
 * A forced conversion at 1x/1x oversampling takes a few ms; this leaves plenty of margin for
 * waking from deep standby too. The sensor drops back to standby by itself once it is done, so
 * waiting longer than needed costs the MCU idle time only, not sensor current.
 */
#define BMP581_FORCED_CONVERSION_MS 30

LOG_MODULE_REGISTER(sensing_hal, LOG_LEVEL_INF);

/*
 * Idle power:
 *  - LSM6DSO32: accelerometer and gyro are powered down by the devicetree (ODR off). They are
 *    only switched on by the motion tracker, which restores that state afterwards.
 *  - BMP581: parked in deep standby by sensing_init() and woken for one forced conversion per
 *    sensing_baro_measure() call.
 */
static struct sensing_hal_device sensing_dev = {
    .baro = DEVICE_DT_GET(DT_NODELABEL(bmp581)),
    .imu = DEVICE_DT_GET(DT_NODELABEL(lsm6dso)),
};

static const struct i2c_dt_spec baro_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(bmp581));
static K_MUTEX_DEFINE(baro_lock);

static bool sensing_ready = false;
static float sea_level_pa = STANDARD_SEA_LEVEL_PA;

/* h = 44330 * (1 - (p / p0)^(1 / 5.255)) */
float sensing_pressure_to_altitude_m(float pressure_pa, float sea_level) {
    return 44330.0f * (1.0f - powf(pressure_pa / sea_level, 0.190295f));
}

int sensing_baro_set_sea_level_pa(float pa) {
    /* sanity range, real sea level pressure is roughly 87000-108500 Pa */
    if (pa < 80000.0f || pa > 110000.0f) {
        return -EINVAL;
    }

    sea_level_pa = pa;
    return 0;
}

float sensing_baro_get_sea_level_pa(void) {
    return sea_level_pa;
}

/* back-calculate the sea level pressure that makes the current reading match a known altitude */
int sensing_baro_calibrate_altitude(float known_altitude_m) {
    struct sensing_baro_sample sample;
    int ret = sensing_baro_measure(&sample);
    if (ret < 0) {
        return ret;
    }

    float pa = sample.pressure_pa / powf(1.0f - known_altitude_m / 44330.0f, 5.255f);
    return sensing_baro_set_sea_level_pa(pa);
}

/*
 * Stop any measurement and enter deep standby (lowest power state, registers are retained).
 * The driver cannot request deep standby (it always writes DEEP_DIS = 1), so standby is
 * requested through it first and deep standby then enabled directly. The driver's own power
 * mode changes take the sensor out of deep standby correctly, see set_power_mode() in the
 * BMP581 driver.
 */
static int baro_enter_deep_standby(void) {
    struct sensor_value mode = { .val1 = BMP5_POWERMODE_STANDBY };

    int ret = sensor_attr_set(sensing_dev.baro, SENSOR_CHAN_ALL,
                              (enum sensor_attribute)BMP5_ATTR_POWER_MODE, &mode);
    if (ret < 0) {
        return ret;
    }

    return i2c_reg_update_byte_dt(&baro_i2c, BMP581_REG_ODR_CONFIG, BMP581_DEEP_DIS, 0);
}

const struct sensing_hal_device *sensing_init(void) {
    if (!device_is_ready(sensing_dev.baro)) {
        LOG_ERR("BMP581 not ready");
        return NULL;
    }

    if (!device_is_ready(sensing_dev.imu)) {
        LOG_ERR("LSM6DSO32 not ready");
        return NULL;
    }

    int ret = baro_enter_deep_standby();
    if (ret < 0) {
        LOG_ERR("BMP581 standby fail %d", ret);
        return NULL;
    }

    sensing_ready = true;
    LOG_INF("sensing init done");
    return &sensing_dev;
}

const struct sensing_hal_device *sensing_handle(void) {
    return &sensing_dev;
}

int sensing_baro_measure(struct sensing_baro_sample *sample) {
    if (!sensing_ready || !sample) {
        return -EINVAL;
    }

    struct sensor_value press, temp;
    struct sensor_value forced = { .val1 = BMP5_POWERMODE_FORCED };

    k_mutex_lock(&baro_lock, K_FOREVER);

    /* wake from deep standby and run a single conversion, the sensor returns to standby itself */
    int ret = sensor_attr_set(sensing_dev.baro, SENSOR_CHAN_ALL,
                              (enum sensor_attribute)BMP5_ATTR_POWER_MODE, &forced);
    if (ret < 0) {
        LOG_ERR("BMP581 forced mode fail %d", ret);
        goto out;
    }

    k_msleep(BMP581_FORCED_CONVERSION_MS);

    ret = sensor_sample_fetch(sensing_dev.baro);
    if (ret < 0) {
        LOG_ERR("BMP581 fetch fail %d", ret);
        goto out;
    }

    ret = sensor_channel_get(sensing_dev.baro, SENSOR_CHAN_PRESS, &press);
    if (ret < 0) {
        goto out;
    }

    ret = sensor_channel_get(sensing_dev.baro, SENSOR_CHAN_AMBIENT_TEMP, &temp);
    if (ret < 0) {
        goto out;
    }

    /* driver reports pressure in kPa, the conversion did not complete if it is still zero */
    if (press.val1 == 0 && press.val2 == 0) {
        ret = -EAGAIN;
        goto out;
    }

    sample->pressure_pa = sensor_value_to_float(&press) * 1000.0f;
    sample->temperature_c = sensor_value_to_float(&temp);
    sample->altitude_m = sensing_pressure_to_altitude_m(sample->pressure_pa, sea_level_pa);
    ret = 0;

out:
    /* always go back to the lowest power state, even if the measurement failed */
    if (baro_enter_deep_standby() < 0) {
        LOG_WRN("BMP581 could not re-enter deep standby");
    }

    k_mutex_unlock(&baro_lock);
    return ret;
}

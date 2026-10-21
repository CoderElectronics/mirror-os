#include "pmic_hal.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <hal/nrf_power.h>

LOG_MODULE_REGISTER(pmic_hal, LOG_LEVEL_INF);

#define MAX17048_REG_VCELL  0x02 /* 78.125 uV/LSB, followed immediately by SOC */
#define MAX17048_REG_MODE   0x06
#define MAX17048_REG_CONFIG 0x0C
#define MAX17048_REG_CRATE  0x16 /* signed, 0.208 %/hr per LSB */
#define MAX17048_MODE_ENSLEEP BIT(13) /* lets CONFIG.SLEEP (and a stuck-low bus) sleep the chip */
#define MAX17048_CONFIG_SLEEP BIT(7)  /* 1 = sleep, 0 = wake, only works while EnSleep is set */

/* nPM1100 tactiveToShip is 200 ms min, add margin */
#define PMIC_SHIP_HOLD_MS 300
#define PMIC_SHIP_FAIL_WAIT_MS 500

#define PMIC_NODE DT_PATH(zephyr_user)

static struct pmic_hal_device pmic_dev = {
    .mode = GPIO_DT_SPEC_GET(PMIC_NODE, npm1100_mode_gpios),
    .chg = GPIO_DT_SPEC_GET(PMIC_NODE, npm1100_chg_gpios),
    .err = GPIO_DT_SPEC_GET(PMIC_NODE, npm1100_err_gpios),
    .shpact = GPIO_DT_SPEC_GET(PMIC_NODE, npm1100_shpact_gpios),
    .fuel_gauge = DEVICE_DT_GET(DT_NODELABEL(max17048)),
    .fuel_gauge_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(max17048)),
};

static bool pmic_ready = false;

/* false when the MAX17048 driver failed to init, e.g. no battery connected */
static bool fuel_gauge_ready = false;

/* MAX17048 registers are 16-bit big-endian words, 8-bit writes have no effect */
static int max17048_read16(uint8_t reg, uint16_t *val) {
    uint8_t buf[2];
    int ret = i2c_write_read_dt(&pmic_dev.fuel_gauge_i2c, &reg, sizeof(reg), buf, sizeof(buf));

    if (ret == 0) {
        *val = sys_get_be16(buf);
    }
    return ret;
}

static int max17048_write16(uint8_t reg, uint16_t val) {
    uint8_t buf[3] = { reg, val >> 8, val & 0xFF };

    return i2c_write_dt(&pmic_dev.fuel_gauge_i2c, buf, sizeof(buf));
}

/*
 * Sleep mode halts the fuel gauge completely, typically 0.5 uA instead of ~23 uA. Only a write to
 * CONFIG.SLEEP (or a power-on reset) wakes it, other I2C traffic does not. While it sleeps it
 * cannot track the battery, so wake it before charging or discharging.
 */
static int fuel_gauge_set_sleep(bool sleep) {
    if (!fuel_gauge_ready) {
        return 0;
    }

    uint16_t config;
    int ret = max17048_read16(MAX17048_REG_CONFIG, &config);
    if (ret < 0) {
        return ret;
    }

    if (sleep) {
        /* QuickStart stays clear, setting it would reset the state of charge estimate */
        ret = max17048_write16(MAX17048_REG_MODE, MAX17048_MODE_ENSLEEP);
        if (ret < 0) {
            return ret;
        }
        return max17048_write16(MAX17048_REG_CONFIG, config | MAX17048_CONFIG_SLEEP);
    }

    /* wake while EnSleep is still set, then clear it so a bus held low cannot put the chip to sleep */
    ret = max17048_write16(MAX17048_REG_CONFIG, config & ~MAX17048_CONFIG_SLEEP);
    if (ret < 0) {
        return ret;
    }
    return max17048_write16(MAX17048_REG_MODE, 0);
}

const struct pmic_hal_device *pmic_init(void) {
    if (!gpio_is_ready_dt(&pmic_dev.mode)
     || !gpio_is_ready_dt(&pmic_dev.chg)
     || !gpio_is_ready_dt(&pmic_dev.err)
     || !gpio_is_ready_dt(&pmic_dev.shpact)) {
        LOG_ERR("pmic gpio rdy err");
        return NULL;
    }


    if (gpio_pin_configure_dt(&pmic_dev.shpact, GPIO_OUTPUT_INACTIVE) < 0
     || gpio_pin_configure_dt(&pmic_dev.mode, GPIO_OUTPUT_INACTIVE) < 0
     || gpio_pin_configure_dt(&pmic_dev.chg, GPIO_INPUT) < 0
     || gpio_pin_configure_dt(&pmic_dev.err, GPIO_INPUT) < 0) {
        LOG_ERR("pmic gpio cfg err");
        return NULL;
    }

    /* a missing fuel gauge is not fatal, battery readings just report 0 */
    fuel_gauge_ready = device_is_ready(pmic_dev.fuel_gauge);

    /* the gauge is powered from the battery, so it is still asleep if we just came out of ship mode (see pmic_enter_ship_mode()). nothing else wakes it. */
    if (fuel_gauge_set_sleep(false) < 0) {
        LOG_WRN("max17048 wake fail");
    }

    pmic_ready = true;
    LOG_INF("pmic init done");
    return &pmic_dev;
}

const struct pmic_hal_device *pmic_handle(void) {
    return &pmic_dev;
}

static bool vbus_present(void) {
    return nrf_power_usbregstatus_vbusdet_get(NRF_POWER);
}

int pmic_get_charge_status(struct pmic_charge_status *status) {
    if (!pmic_ready || !status) {
        return -EINVAL;
    }

    /* flags are active-low in the devicetree so 1 == asserted */
    int chg = gpio_pin_get_dt(&pmic_dev.chg);
    int err = gpio_pin_get_dt(&pmic_dev.err);
    if (chg < 0 || err < 0) {
        return chg < 0 ? chg : err;
    }

    status->charging = chg == 1;
    status->error = err == 1;
    status->vbus_present = vbus_present();
    return 0;
}

int pmic_get_battery_status(struct pmic_battery_status *status) {
    if (!pmic_ready || !status) {
        return -EINVAL;
    }

    if (!fuel_gauge_ready) {
        *status = (struct pmic_battery_status){0};
        return 0;
    }

    /* VCELL (0x02) and SOC (0x04) are adjacent, read both in one transaction */
    uint8_t reg = MAX17048_REG_VCELL;
    uint8_t buf[4];
    int ret = i2c_write_read_dt(&pmic_dev.fuel_gauge_i2c, &reg, sizeof(reg), buf, sizeof(buf));
    if (ret < 0) {
        LOG_ERR("max17048 vcell/soc read fail %d", ret);
        return ret;
    }

    uint16_t vcell = sys_get_be16(&buf[0]);
    uint16_t soc = sys_get_be16(&buf[2]);

    reg = MAX17048_REG_CRATE;
    ret = i2c_write_read_dt(&pmic_dev.fuel_gauge_i2c, &reg, sizeof(reg), buf, 2);
    if (ret < 0) {
        LOG_ERR("max17048 crate read fail %d", ret);
        return ret;
    }

    int16_t crate = (int16_t)sys_get_be16(buf);

    /* 78.125 uV/LSB == 5/64 mV/LSB */
    status->voltage_mv = ((uint32_t)vcell * 5) / 64;
    status->percent = MIN(soc >> 8, 100);
    status->rate_mpct_per_hr = (int32_t)crate * 208;

    return 0;
}

/* approximate battery current in mA (+ charging) given the battery's rated capacity */
int32_t pmic_rate_to_ma(int32_t rate_mpct_per_hr, uint32_t capacity_mah) {
    return (int32_t)(((int64_t)rate_mpct_per_hr * capacity_mah) / 100000);
}

int pmic_set_forced_pwm(bool forced) {
    if (!pmic_ready) {
        return -EINVAL;
    }

    return gpio_pin_set_dt(&pmic_dev.mode, forced ? 1 : 0);
}

/* optimized ship mode, gets to around 1.43uA over 10s average or approx 10-14yrs on full 150mah cell, requires USB power to exit */
int pmic_enter_ship_mode(void) {
    if (!pmic_ready) {
        return -EINVAL;
    }

    /* with VBUS up the nPM1100 would just power-cycle us straight back out of ship mode */
    if (vbus_present()) {
        LOG_WRN("vbus present");
        return -EBUSY;
    }

    LOG_INF("entering ship mode");

    if (fuel_gauge_set_sleep(true) < 0) {
        LOG_WRN("fuel guage sleep issue");
    }

    int ret = gpio_pin_set_dt(&pmic_dev.shpact, 1);
    if (ret < 0) {
        fuel_gauge_set_sleep(false);
        return ret;
    }

    k_msleep(PMIC_SHIP_HOLD_MS + PMIC_SHIP_FAIL_WAIT_MS);

    /* still running means ship mode did not engage, get the gauge tracking the battery again */
    gpio_pin_set_dt(&pmic_dev.shpact, 0);
    fuel_gauge_set_sleep(false);
    LOG_ERR("ship mode failed");
    return -EIO;
}

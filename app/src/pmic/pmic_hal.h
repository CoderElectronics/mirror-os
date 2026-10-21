#pragma once

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>

struct pmic_hal_device {
    /* nPM1100 control/status pins */
    struct gpio_dt_spec mode;   /* out: 0 = auto hysteretic/PWM, 1 = forced PWM */
    struct gpio_dt_spec chg;    /* in:  open-drain, asserted while charging */
    struct gpio_dt_spec err;    /* in:  open-drain, asserted on charger error */
    struct gpio_dt_spec shpact; /* out: high for >= 200 ms enters ship mode */

    /* MAX17048 fuel gauge (driver device is used for readiness, registers are read directly) */
    const struct device *fuel_gauge;
    struct i2c_dt_spec fuel_gauge_i2c;
};

struct pmic_charge_status {
    bool charging;      /* CHG asserted */
    bool error;         /* ERR asserted (NTC fault, timeout, thermal, etc.) */
    bool vbus_present;  /* USB 5V present, from the nRF52833 USBREGSTATUS */
};

struct pmic_battery_status {
    uint32_t voltage_mv;
    uint8_t percent;            /* 0-100 */
    int32_t rate_mpct_per_hr;   /* MAX17048 CRATE, milli-percent of capacity per hour. + charging, - discharging */
};

const struct pmic_hal_device *pmic_init(void);
const struct pmic_hal_device *pmic_handle(void);

int pmic_get_charge_status(struct pmic_charge_status *status);
int pmic_get_battery_status(struct pmic_battery_status *status);
int32_t pmic_rate_to_ma(int32_t rate_mpct_per_hr, uint32_t capacity_mah);
int pmic_set_forced_pwm(bool forced);
int pmic_enter_ship_mode(void);

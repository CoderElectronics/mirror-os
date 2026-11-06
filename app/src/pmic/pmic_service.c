#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "pmic_hal.h"
#include "apps/service_registry.h"

LOG_MODULE_REGISTER(pmic_service, LOG_LEVEL_INF);

/*
 * Puts the device into ship mode when the battery gets low, so it does not sit in storage on a
 * cell that is draining toward damage. Only needs to be roughly right, so it checks rarely: one
 * fuel gauge read every few minutes costs next to nothing.
 */
#define PMIC_SHIP_VOLTAGE_MV 3450
#define PMIC_CHECK_PERIOD_S  300
#define PMIC_LOW_READINGS 2

static struct k_work_delayable check_work;
static int low_readings = 0;

static void check_handler(struct k_work *work) {
    struct pmic_battery_status battery;


    /* 0 mV means no reading (no battery or fuel gauge), not an empty battery */
    if (pmic_get_battery_status(&battery) == 0 && battery.voltage_mv != 0
     && battery.voltage_mv <= PMIC_SHIP_VOLTAGE_MV) {
        low_readings++;
        LOG_WRN("batt low: %u mV (%d/%d)", battery.voltage_mv, low_readings, PMIC_LOW_READINGS);

        if (low_readings >= PMIC_LOW_READINGS) {
            /* does not return on success, refuses while USB is connected */
            int ret = pmic_enter_ship_mode();
            LOG_ERR("ship mode failed (%d)", ret);
        }
    } else {
        low_readings = 0;
    }

    k_work_reschedule(&check_work, K_SECONDS(PMIC_CHECK_PERIOD_S));
}

static int pmic_service_init(void) {
    k_work_init_delayable(&check_work, check_handler);
    k_work_schedule(&check_work, K_SECONDS(PMIC_CHECK_PERIOD_S));
    return 0;
}

SERVICE_REGISTER(pmic, "pmic", pmic_service_init);

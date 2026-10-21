#include <apps/app_registry.h>
#include <pmic/pmic_hal.h>
#include <lcd/fonts/Mirror_Icons12.h>

int demo_ship_mode(void) {
    pmic_enter_ship_mode();

    return 0;
}

APP_REGISTER(ship_mode_demo, "Ship Mode Demo", ICON_BATTERY_0, demo_ship_mode);

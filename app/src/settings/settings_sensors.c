#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(settings_sensors, LOG_LEVEL_INF);

enum {
    SETTINGS_SENSORS_IMU = 1,
    SETTINGS_SENSORS_BARO,
    SETTINGS_NFC_WALLET,
    SETTINGS_NFC_TAG,
};

/* NFC and sensor settings */
static layouts_menu_item_t settings_nfc_sensors_items[] = {
    {.text = "IMU",           .icon = ICON_COMPASS,            .action_id = SETTINGS_SENSORS_IMU},
    {.text = "Barometer",     .icon = ICON_WATERDROP,          .action_id = SETTINGS_SENSORS_BARO},
    {.text = "NFC Wallet",    .icon = ICON_WALLET,             .action_id = SETTINGS_NFC_WALLET},
    {.text = "NFC Tag",       .icon = ICON_QRCODE,             .action_id = SETTINGS_NFC_TAG},
};

int settings_sensors() {
    int selection = layouts_menu_scroll(
        "NFC & Sensors",
        ICON_WALLET,
        &Org_01,
        settings_nfc_sensors_items,
        sizeof(settings_nfc_sensors_items) / sizeof(settings_nfc_sensors_items[0])
    );

    switch(selection) {
        case -1:
            break;
    }

    return 0;
}

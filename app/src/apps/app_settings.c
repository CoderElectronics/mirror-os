#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(app_settings, LOG_LEVEL_INF);

enum {
    SETTINGS_THREAD = 1,
    SETTINGS_BLUETOOTH,
    SETTINGS_BATTERY,
    SETTINGS_HAPTICS,
    SETTINGS_SENSORS,
    SETTINGS_STORAGE,
    SETTINGS_TIME,
    SETTINGS_ABOUT,

    // Sensors submenu
    SETTINGS_SENSORS_IMU,
    SETTINGS_SENSORS_BARO,
    SETTINGS_SENSORS_NFC_WALLET,
    SETTINGS_SENSORS_NFC_TAG,
};

/* NFC and sensor settings */

static layouts_menu_item_t settings_nfc_sensors_items[] = {
    {.text = "IMU",           .icon = ICON_COMPASS,            .action_id = SETTINGS_SENSORS_IMU},
    {.text = "Barometer",     .icon = ICON_WATERDROP,          .action_id = SETTINGS_SENSORS_BARO},
    {.text = "NFC Wallet",    .icon = ICON_WALLET,             .action_id = SETTINGS_SENSORS_NFC_WALLET},
    {.text = "NFC Tag",       .icon = ICON_QRCODE,             .action_id = SETTINGS_SENSORS_NFC_TAG},
};


int app_settings_sensors() {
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

/* Root settings menu */

static layouts_menu_item_t settings_root_items[] = {
    {.text = "Thread",        .icon = ICON_BRANCH_HORIZONTAL,  .action_id = SETTINGS_THREAD},
    {.text = "Bluetooth",     .icon = ICON_BLUETOOTH,          .action_id = SETTINGS_BLUETOOTH},
    {.text = "Battery",       .icon = ICON_BATTERY_0,          .action_id = SETTINGS_BATTERY},
    {.text = "Haptics",       .icon = ICON_VIBRATE,            .action_id = SETTINGS_HAPTICS},
    {.text = "NFC & Sensors", .icon = ICON_WALLET,             .action_ptr = app_settings_sensors, .has_action_ptr = true},
    {.text = "Storage",       .icon = ICON_DOWNLOAD_CLOUD,     .action_id = SETTINGS_STORAGE},
    {.text = "Time",          .icon = ICON_CLOCK,              .action_id = SETTINGS_TIME},
    {.text = "About",         .icon = ICON_STAR,               .action_id = SETTINGS_ABOUT},
};

int app_settings() {
    bool run = true;

    while (run) {
        int selection = layouts_menu_scroll(
            "Settings",
            ICON_SETTINGS,
            &Org_01,
            settings_root_items,
            sizeof(settings_root_items) / sizeof(settings_root_items[0])
        );

        switch(selection) {
            case -1:
                run = false;
                break;
            case 0:
                // ptr success, keep going
                break;
        }
    }

    return 0;
}

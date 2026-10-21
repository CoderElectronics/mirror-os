#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include <zephyr/logging/log.h>

#include "settings_nfc.h"
#include "settings_firmware.h"
#include "settings_about.h"
#include "settings_storage.h"
#include "settings_time.h"
#include "settings_battery.h"

/* not just "settings": that is the name of the Zephyr settings subsystem's log module */
LOG_MODULE_REGISTER(settings_menu, LOG_LEVEL_INF);

enum {
    SETTINGS_THREAD = 1,
    SETTINGS_BLUETOOTH,

    SETTINGS_HAPTICS,
    SETTINGS_STORAGE,
    SETTINGS_ABOUT,
};

/* root settings menu */
static layouts_menu_item_t settings_root_items[] = {
    {.text = "Thread",        .icon = ICON_BRANCH_HORIZONTAL,  .action_id = SETTINGS_THREAD},
    {.text = "Bluetooth",     .icon = ICON_BLUETOOTH,          .action_id = SETTINGS_BLUETOOTH},
    {.text = "Battery",       .icon = ICON_BATTERY_0,          .action_ptr = settings_battery,  .has_action_ptr = true},
    {.text = "Haptics",       .icon = ICON_VIBRATE,            .action_id = SETTINGS_HAPTICS},
    {.text = "NFC",           .icon = ICON_WALLET,             .action_ptr = settings_nfc,  .has_action_ptr = true},
    {.text = "Storage",       .icon = ICON_DOWNLOAD_CLOUD,     .action_ptr = settings_storage,  .has_action_ptr = true},
    {.text = "Time",          .icon = ICON_CLOCK,              .action_ptr = settings_time,     .has_action_ptr = true},
    {.text = "About",         .icon = ICON_STAR,               .action_ptr = settings_about,    .has_action_ptr = true},
    {.text = "FW Update",     .icon = ICON_SMARTPHONE,         .action_ptr = settings_firmware, .has_action_ptr = true},
};

int settings() {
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

#include <stdint.h>
#include <stdbool.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/haptics/drv2605.h>

#include "global_config.h"

#include "haptics/haptics_hal.h"
#include "input/input_hal.h"
#include "pmic/pmic_hal.h"
#include "rtc/rtc_hal.h"
#include "sensing/baro_hal.h"
#include "sensing/imu_hal.h"
#include "usb/usbmode.h"

#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/fonts/Org_01.h"
#include "lcd/fonts/Mirror_Icons12.h"

#include "tick_engine/tick_engine.h"

#include "apps/demo_haptics.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

void face_selection_menu(void) {
    struct fs_dir_t dir;
    struct fs_dirent entry;
    fs_dir_t_init(&dir);

    if (fs_opendir(&dir, "/storage/face") != 0) {
        return;
    }

    layouts_menu_item_t *items = NULL;
    char **paths = NULL;
    int count = 0;

    while (fs_readdir(&dir, &entry) == 0 && entry.name[0] != '\0') {
        char *ext = strrchr(entry.name, '.');

        if (entry.type != FS_DIR_ENTRY_FILE || !ext || strcmp(ext, ".mbin") != 0) {
            continue;
        }

        char filepath[64];
        snprintf(filepath, sizeof(filepath), "/storage/face/%s", entry.name);

        bin_header_t meta;
        if (tick_load_metadata(filepath, &meta)) {
            items = realloc(items, (count + 1) * sizeof(layouts_menu_item_t));
            paths = realloc(paths, (count + 1) * sizeof(char *));

            paths[count] = malloc(strlen(filepath) + 1);
            strcpy(paths[count], filepath);

            char *name_str = malloc(strlen(meta.name) + 1);
            strcpy(name_str, meta.name);

            uint8_t *icon_bmp = malloc(18);
            memcpy(icon_bmp, meta.icon, 18);

            items[count].text = name_str;

            items[count].has_bitmap = true;
            items[count].bitmap = icon_bmp;

            items[count].action_id = count;

            count++;
        }
    }
    fs_closedir(&dir);

    if (count > 0) {
        int selection = layouts_menu_scroll("Faces", ICON_LIGHTNING, &Org_01, items, count);

        if (selection >= 0) {
            tick_launch(paths[selection]);
        }
    }

    // Free all dynamically allocated memory
    for (int i = 0; i < count; i++) {
        free((void *)items[i].text);
        free((void *)items[i].bitmap);
        free(paths[i]);
    }

    free(items);
    free(paths);
}

enum {
    SETTINGS_THREAD = 1,
    SETTINGS_BLUETOOTH,
    SETTINGS_BATTERY,
    SETTINGS_HAPTICS,
    SETTINGS_SENSORS,
    SETTINGS_STORAGE,
    SETTINGS_TIME,
    SETTINGS_ABOUT
};

static layouts_menu_item_t system_settings_items[] = {
    {.text = "Thread",        .icon = ICON_BRANCH_HORIZONTAL,  .action_id = SETTINGS_THREAD},
    {.text = "Bluetooth",     .icon = ICON_BLUETOOTH,          .action_id = SETTINGS_BLUETOOTH},
    {.text = "Battery",       .icon = ICON_BATTERY_0,          .action_id = SETTINGS_BATTERY},
    {.text = "Haptics",       .icon = ICON_VIBRATE,            .action_id = SETTINGS_HAPTICS},
    {.text = "NFC & Sensors", .icon = ICON_WALLET,             .action_id = SETTINGS_SENSORS},
    {.text = "Storage",       .icon = ICON_DOWNLOAD_CLOUD,     .action_id = SETTINGS_STORAGE},
    {.text = "Time",          .icon = ICON_CLOCK,              .action_id = SETTINGS_TIME},
    {.text = "About",         .icon = ICON_STAR,               .action_id = SETTINGS_ABOUT},
};

void system_settings() {
    LOG_INF("Started settings");

    int count = sizeof(system_settings_items) / sizeof(system_settings_items[0]);
    int selection = layouts_menu_scroll("Settings", ICON_WRENCH, &Org_01, system_settings_items, count);

    switch(selection) {
        case -1:
            break;
    }
}

// Define action IDs for handling the result
enum {
    MENU_ACTION_HAPTIC = 1,
    MENU_ACTION_FACES,
    MENU_ACTION_SETTINGS
};

// 1. Declare your items (Statically allocated to save stack/heap space)
static layouts_menu_item_t my_menu_items[] = {
    {.text = "Haptic Demo",  .icon = ICON_VIBRATE,   .action_id = MENU_ACTION_HAPTIC},
    {.text = "Faces",        .icon = ICON_LIGHTNING, .action_id = MENU_ACTION_FACES},
    {.text = "Settings",     .icon = ICON_WRENCH,    .action_id = MENU_ACTION_SETTINGS},
};

void mixel_layout_demo() {
    LOG_INF("Started layout demo");

    int count = sizeof(my_menu_items) / sizeof(my_menu_items[0]);

    // Blocks until user selects an option
    int selection = layouts_menu_scroll("App Menu", ICON_HOME, &Org_01, my_menu_items, count);

    // 3. Handle the returned ID
    switch(selection) {
        case MENU_ACTION_HAPTIC:
            demo_haptics();
            break;
        case MENU_ACTION_FACES:
            face_selection_menu();
            break;
        case MENU_ACTION_SETTINGS:
            system_settings();
            break;
        case -1:
            break;
    }

}

/*
USBD_DEVICE_DEFINE(sample_usbd,
                   DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)),
                   0x2FE3, 0x0001);

USBD_CONFIGURATION_DEFINE(sample_config, USB_SCD_SELF_POWERED, 100, NULL);

USBD_DESC_LANG_DEFINE(sample_lang);
USBD_DESC_MANUFACTURER_DEFINE(sample_mfr, "Nordic Semiconductor");
USBD_DESC_PRODUCT_DEFINE(sample_product, "nRF52833 Storage");
*/

/**
 * @brief Configures, initializes, and enables the new USBD stack.
 */
/*int setup_usb_storage(void)
{
    int ret;

    usbd_add_descriptor(&sample_usbd, &sample_lang);
    usbd_add_descriptor(&sample_usbd, &sample_mfr);
    usbd_add_descriptor(&sample_usbd, &sample_product);

    ret = usbd_add_configuration(&sample_usbd, USBD_SPEED_FS, &sample_config);
    if (ret) {
        LOG_ERR("Failed to add configuration: %d", ret);
        return ret;
    }

    ret = usbd_register_all_classes(&sample_usbd, USBD_SPEED_FS, 1, NULL);
    if (ret) {
        LOG_ERR("Failed to register USB classes: %d", ret);
        return ret;
    }

    ret = usbd_init(&sample_usbd);
    if (ret) {
        LOG_ERR("Failed to initialize USB device: %d", ret);
        return ret;
    }

    ret = usbd_enable(&sample_usbd);
    if (ret) {
        LOG_ERR("Failed to enable USB device: %d", ret);
        return ret;
    }

    LOG_INF("USBD stack enabled successfully. Mass Storage should be visible!");

    return 0;
}*/


int main(void) {
    const struct device *display_handle = lcd_init();
    if (!display_handle) {
        LOG_ERR("Failed to initialize HAL.");
        return -1;
    }

    const struct device *haptics_handle = haptics_init();
    if (!haptics_handle) {
        LOG_ERR("Failed to get haptics handle.");
        return -1;
    }

    const struct input_hal_device *input_handle = input_init();
    if (!input_handle) {
        LOG_ERR("Failed to get input handle.");
        return -1;
    }

    k_msleep(100);

    for (;;) {
        mixel_layout_demo();
    }

    k_msleep(100000);
    return 0;
}

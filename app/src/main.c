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

#include "apps/face_analog.h"
#include "apps/face_digital.h"
#include "apps/demo_haptics.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/*
void draw_huge_digit(int x, int y, int digit, int color) {
    static const uint8_t digits[10][5] = {
        {7, 5, 5, 5, 7}, {3, 1, 1, 1, 1}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
        {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
        {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}
    };

    int size = 11;
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (digits[digit][row] & (1 << (2 - col))) {
                lcd_fill_rect(x + col * size, y + row * size, size, size, color);
            }
        }
    }
}

void draw_face_chunky_digital(int h, int m) {
    lcd_fill_rect(0, 0, 128, 64, 1);
    lcd_fill_rect(0, 64, 128, 64, 0);

    int display_h = h % 12;
    if (display_h == 0) display_h = 12;

    int h_tens = display_h / 10;
    int h_ones = display_h % 10;
    int m_tens = m / 10;
    int m_ones = m % 10;

    if (h_tens > 0) {
        draw_huge_digit(24, 5, h_tens, 0);
    }
    draw_huge_digit(71, 5, h_ones, 0);
    draw_huge_digit(24, 68, m_tens, 1);
    draw_huge_digit(71, 68, m_ones, 1);

    if (h >= 12) {
        lcd_fill_rect(112, 10, 8, 8, 0);
    } else {
        lcd_draw_rect(112, 10, 8, 8, 0);
    }

    lcd_fill_rect(34, 58, 60, 13, 1);
    lcd_draw_rect(34, 58, 60, 13, 0);

    lcd_draw_font_lc(46, 62, "OCT 14", &Org_01, 0, 1);
}*/

/*
void haptics_demo(void) {
    // 2. Initialize the Hardware Buttons
    if (!gpio_is_ready_dt(&btn_up) || !gpio_is_ready_dt(&btn_down) || !gpio_is_ready_dt(&btn_select)) {
        return; // Handle error: buttons not ready in device tree
    }
    gpio_pin_configure_dt(&btn_up, GPIO_INPUT);
    gpio_pin_configure_dt(&btn_down, GPIO_INPUT);
    gpio_pin_configure_dt(&btn_select, GPIO_INPUT);

    bool last_up_state = false;
    bool last_down_state = false;
    bool last_select_state = false;
    bool changed = true;
    int effect_num = 0;

    while (1) {
        bool curr_up_state = gpio_pin_get_dt(&btn_up) == 1;
        bool curr_down_state = gpio_pin_get_dt(&btn_down) == 1;
        bool curr_select_state = gpio_pin_get_dt(&btn_select) == 1;

        if (curr_up_state && !last_up_state && effect_num < 124 ) {
            effect_num++;
            changed = true;
        }
        if (curr_down_state && !last_down_state && effect_num > 0) {
            effect_num--;
            changed = true;
        }
        if (curr_select_state && !last_select_state) {
            struct drv2605_rom_data cur_effect = haptics_effect_single(effect_num);
            haptics_play(&cur_effect);
            k_msleep(250);
        }

        if (changed) {
            char str[34];
            snprintf(str, sizeof(str), "%d", effect_num);

            lcd_clear();
            lcd_draw_font_lc(10, 10, "Effect #", &Org_01, 1, 2);
            lcd_draw_font_lc(10, 25, str, &Org_01, 1, 7);
            lcd_update();
            changed = false;

            k_msleep(250);
        }

        k_msleep(33);
    }
}*/

void watch_simulated_loop(void (*face_ptr)(int, int, int, bool)) {
    int artificial_h = 10;
    int artificial_m = 9;

    while (1) {
        lcd_clear(1);
        face_ptr(artificial_h, artificial_m, 0, false);
        lcd_update();

        // Timekeeping simulation
        artificial_m++;

        if (artificial_m >= 60) {
            artificial_m = 0;
            artificial_h++;
            if (artificial_h >= 24) artificial_h = 0;
        }

        k_msleep(60000);
    }
}

// Define action IDs for handling the result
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

// 1. Declare your items (Statically allocated to save stack/heap space)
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
    int selection = layouts_menu_scroll("Settings", ICON_BATTERY_CHARGE, &Org_01, system_settings_items, count);

    switch(selection) {
        case -1:
            break;
    }

}

// Define action IDs for handling the result
enum {
    MENU_ACTION_DIGITAL = 1,
    MENU_ACTION_ANALOG,
    MENU_ACTION_HAPTIC,
    MENU_ACTION_SETTINGS
};

// 1. Declare your items (Statically allocated to save stack/heap space)
static layouts_menu_item_t my_menu_items[] = {
    {.text = "Digital Face", .icon = ICON_WATCH,   .action_id = MENU_ACTION_DIGITAL},
    {.text = "Analog Face",  .icon = ICON_ALARM,   .action_id = MENU_ACTION_ANALOG},
    {.text = "Haptic Demo",  .icon = ICON_VIBRATE, .action_id = MENU_ACTION_HAPTIC},
    {.text = "Settings",     .icon = ICON_WRENCH,  .action_id = MENU_ACTION_SETTINGS},
};

void mixel_layout_demo() {
    LOG_INF("Started layout demo");

    int count = sizeof(my_menu_items) / sizeof(my_menu_items[0]);

    // Blocks until user selects an option
    int selection = layouts_menu_scroll("App Menu", ICON_GRID_MIXED, &Org_01, my_menu_items, count);

    // 3. Handle the returned ID
    switch(selection) {
        case MENU_ACTION_DIGITAL:
            watch_simulated_loop(&face_digital);
            break;
        case MENU_ACTION_ANALOG:
            watch_simulated_loop(&face_analog);
            break;
        case MENU_ACTION_HAPTIC:
            demo_haptics();
            break;
        case MENU_ACTION_SETTINGS:
            system_settings();
            break;
        case -1:
            break;
    }

}

#define MAX_PATH_LEN 128
void storage_demo(void) {
    int index = 0;
    const char *mnt_point_name = NULL;
    int rc;

    printk("Scanning available mount points...\n");

    /* Loop through all active mounts until fs_readmount returns no more items */
    while (fs_readmount(&index, &mnt_point_name) == 0 && mnt_point_name != NULL) {
        char file_path[MAX_PATH_LEN];
        struct fs_file_t file;

        printk("Found mount point: %s\n", mnt_point_name);

        /* Safeguard against buffer overflows while constructing the path */
        rc = snprintf(file_path, sizeof(file_path), "%s/test.txt", mnt_point_name);
        if (rc < 0 || rc >= sizeof(file_path)) {
            printk("Error: Path length too long for %s\n", mnt_point_name);
            continue;
        }

        /* Initialize file system file structure object */
        fs_file_t_init(&file);

        /* Create the file if it does not exist, and open it for writing */
        rc = fs_open(&file, file_path, FS_O_CREATE | FS_O_WRITE);
        if (rc < 0) {
            printk("Failed to create file %s (Error: %d)\n", file_path, rc);
            continue;
        }

        /* Write text to the file */
        const char *text = "Hello from Zephyr RTOS!";
        rc = fs_write(&file, text, strlen(text));
        if (rc < 0) {
            printk("Failed to write to file %s (Error: %d)\n", file_path, rc);
        } else {
            printk("Successfully created and wrote to: %s\n", file_path);
        }

        /* Always close the file handle to flush data and release resources */
        fs_close(&file);
    }

    printk("Finished iterating mounts.\n");
}

void storage_list_files(void)
{
	struct fs_dir_t dirp;
	static struct fs_dirent entry;
	int rc;

	fs_dir_t_init(&dirp);

	rc = fs_opendir(&dirp, "/storage");
	if (rc < 0) {
		printk("storage: failed to open /storage (%d)\n", rc);
		return;
	}

	printk("Files in /storage:\n");

	for (;;) {
		rc = fs_readdir(&dirp, &entry);
		if (rc < 0) {
			printk("storage: fs_readdir failed (%d)\n", rc);
			break;
		}

		/* entry.name[0] == 0 marks end-of-directory */
		if (entry.name[0] == 0) {
			break;
		}

		if (entry.type == FS_DIR_ENTRY_DIR) {
			printk("  [DIR ] %s\n", entry.name);
		} else {
			printk("  [FILE] %-32s %zu bytes\n", entry.name, (size_t)entry.size);
		}
	}

	fs_closedir(&dirp);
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

    //mixel_scrolling_demo();
    //storage_demo();
    //setup_usb_storage();
    //haptics_demo();
    storage_list_files();

    for (;;) {
        mixel_layout_demo();
    }

    k_msleep(100000);
    return 0;
}

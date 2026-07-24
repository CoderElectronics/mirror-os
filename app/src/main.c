#include <stdint.h>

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
void mixel_render_icon(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    unsigned char label = *(unsigned char *)node->user_data;

    // Utilize the left-upper corner aligned font primitive
    lcd_draw_char_lc(abs_x, abs_y, label, &Mirror_Icons12, 0, 1); //[cite: 3, 4]
}

typedef struct {
    const char *text;
    const GFXfont *font; //[cite: 4]
    int color;
    uint8_t size;
} mixel_label_data_t;

void mixel_render_label(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    mixel_label_data_t *label = (mixel_label_data_t *)node->user_data;

    // Utilize the left-upper corner aligned font primitive
    lcd_draw_font_lc(abs_x, abs_y, label->text, label->font, label->color, label->size); //[cite: 3, 4]
}

void mixel_render_fill_rect(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;
    // Utilize the fast solid fill primitive
    lcd_fill_rect(abs_x, abs_y, node->width, node->height, color); //[cite: 3, 4]
}

void mixel_render_fill_rect_round(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;
    // Utilize the fast solid fill primitive
    lcd_fill_round_rect(abs_x, abs_y, node->width, node->height, node->height / 3, color); //[cite: 3, 4]
}

void mixel_render_rect(mixel_node_t *node, int abs_x, int abs_y) {
    // Cast user_data directly to an integer for the color value
    int color = (int)(intptr_t)node->user_data;

    // Utilize the fast rect drawing primitive[cite: 3]
    lcd_draw_rect(abs_x, abs_y, node->width, node->height, color); //[cite: 3]
}

void mixel_render_menu_row(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;

    // Draw the standard row background primitive
    lcd_fill_round_rect(abs_x, abs_y, node->width, node->height, node->height / 3, color); //[cite: 3, 4]

    // NEW: If this node is currently selected by the focus manager, draw an indicator
    if (node->is_focused) {
        // Draw a thick black indicator block on the left edge to show the cursor
        //lcd_draw_round_rect(abs_x+1, abs_y+1, node->width-2, node->height-2, (node->height-2) / 3, 0);
        lcd_draw_round_rect(abs_x+2, abs_y+2, node->width-4, node->height-4, (node->height-4) / 3, 0);
    }
}

// 1. Get the GPIO specifications directly from your DTS node labels
static const struct gpio_dt_spec btn_up = GPIO_DT_SPEC_GET(DT_ALIAS(upbtn), gpios);
static const struct gpio_dt_spec btn_down = GPIO_DT_SPEC_GET(DT_ALIAS(downbtn), gpios);
static const struct gpio_dt_spec btn_select = GPIO_DT_SPEC_GET(DT_ALIAS(selectbtn), gpios);

#define NUM_MENU_ITEMS 6
#define ROW_HEIGHT 30

void mixel_scrolling_demo(void) {
    if (!gpio_is_ready_dt(&btn_up) || !gpio_is_ready_dt(&btn_down) || !gpio_is_ready_dt(&btn_select)) {
        return;
    }
    gpio_pin_configure_dt(&btn_up, GPIO_INPUT);
    gpio_pin_configure_dt(&btn_down, GPIO_INPUT);
    gpio_pin_configure_dt(&btn_select, GPIO_INPUT);

    mixel_node_t menu_root;
    mixel_node_t clip_layer;
    mixel_node_t scroll_layer;
    mixel_node_t top_menu_bar;
    mixel_node_t menu_title;

    mixel_node_t row_containers[NUM_MENU_ITEMS];
    mixel_node_t row_labels[NUM_MENU_ITEMS];
    mixel_node_t row_icons[NUM_MENU_ITEMS];

    mixel_label_data_t label_data[NUM_MENU_ITEMS] = {
        {"Bluetooth", &Org_01, 0, 1},
        {"Watchface", &Org_01, 0, 1},
        {"Sensors",   &Org_01, 0, 1},
        {"Settings",  &Org_01, 0, 1},
        {"Battery",   &Org_01, 0, 1},
        {"System",    &Org_01, 0, 1}
    };

    unsigned char icon_data[NUM_MENU_ITEMS] = {
        ICON_WIFI_TWO,
        ICON_HOME,
        ICON_FILTER,
        ICON_BATTERY_ONE,
        ICON_BATTERY_TWO,
        ICON_BATTERY_THREE
    };

    mixel_node_init(&menu_root, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL); //[cite: 2]

    mixel_node_init(&clip_layer, 0, 17, 128, 112, true, false, NULL);
    mixel_node_add_child(&menu_root, &clip_layer);

    mixel_node_init(&scroll_layer, 0, 1, 128, 112, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    // 4. Build the scrollable list hierarchy
    for (int i = 0; i < NUM_MENU_ITEMS; i++) {
        // outline for the box - MARKED AS FOCUSABLE (true)
        mixel_node_init(&row_containers[i], 4, 4 + (i * ROW_HEIGHT), 120, 26, false, true, mixel_render_menu_row);
        row_containers[i].user_data = (void *)1;

        mixel_node_init(&row_icons[i], 7, 7, 12, 12, false, false, mixel_render_icon);
        row_icons[i].user_data = &icon_data[i];

        mixel_node_init(&row_labels[i], 25, 11, 90, 16, false, false, mixel_render_label);
        row_labels[i].user_data = &label_data[i];

        mixel_node_add_child(&row_containers[i], &row_labels[i]);
        mixel_node_add_child(&row_containers[i], &row_icons[i]);
        mixel_node_add_child(&scroll_layer, &row_containers[i]);
    }

    // menu bar
    mixel_node_init(&top_menu_bar, 0, 0, 128, 16, false, false, mixel_render_fill_rect);
    top_menu_bar.user_data = (void *)1;
    mixel_node_add_child(&menu_root, &top_menu_bar);

    static mixel_label_data_t title_data = {"App Menu", &Org_01, 0, 1};
    mixel_node_init(&menu_title, 5, 5, 60, 16, false, false, mixel_render_label);
    menu_title.user_data = &title_data;
    mixel_node_add_child(&top_menu_bar, &menu_title);

    // flattens all nodes marked "focusable=true" into the navigation array
    mixel_ui_update_focus_list(&menu_root);

    bool last_up_state = false;
    bool last_down_state = false;
    bool last_select_state = false;

    mixel_anim_t scroll_anim = {0};

    int SCROLL_PADDING = 4;
    int VIEWPORT_HEIGHT = 112;

    struct drv2605_rom_data click_seq = haptics_effect_single(24);
    struct drv2605_rom_data success_seq = haptics_effect_single(83);

    while (1) {
        bool curr_up_state = gpio_pin_get_dt(&btn_up) == 1;
        bool curr_down_state = gpio_pin_get_dt(&btn_down) == 1;
        bool curr_select_state = gpio_pin_get_dt(&btn_select) == 1;

        if (curr_up_state && !last_up_state) {
            mixel_ui_nav_prev();
            haptics_play(&click_seq);
        }
        if (curr_down_state && !last_down_state) {
            mixel_ui_nav_next();
            haptics_play(&click_seq);
        }
        if (curr_select_state && !last_select_state) {
            haptics_play(&success_seq);
            return;
        }

        last_up_state = curr_up_state;
        last_down_state = curr_down_state;
        last_select_state = curr_select_state;

        mixel_node_t *focused_node = mixel_ui_get_focused();
        if (focused_node) {
            // track where we *want* the scroll layer to be
            int target_scroll_y = scroll_layer.y;

            // for checking bounds, we calculate based on the animation's destination,
            int virtual_y = (scroll_anim.active) ? scroll_anim.end_val : scroll_layer.y;
            int screen_y = virtual_y + focused_node->y;

            // check if cursor violates padding boundaries
            if (screen_y < SCROLL_PADDING) {
                target_scroll_y = SCROLL_PADDING - focused_node->y;
            }
            else if (screen_y + focused_node->height > VIEWPORT_HEIGHT - SCROLL_PADDING) {
                target_scroll_y = (VIEWPORT_HEIGHT - SCROLL_PADDING) - (focused_node->y + focused_node->height);
            }

            // if the target changed and we aren't currently heading there, start a smooth 150ms slide
            if (target_scroll_y != scroll_layer.y &&
                (!scroll_anim.active || scroll_anim.end_val != target_scroll_y)) {

                mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
            }
        }

        mixel_anim_tick(&scroll_anim);

        lcd_clear();
        mixel_render_tree(&menu_root, 0, 0);
        lcd_update();

        k_msleep(15);
    }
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

// Define action IDs for handling the result
enum {
    MENU_ACTION_BLUETOOTH = 1,
    MENU_ACTION_WATCHFACE,
    MENU_ACTION_SENSORS
};

// 1. Declare your items (Statically allocated to save stack/heap space)
static mixel_menu_item_t my_menu_items[] = {
    {.text = "Bluetooth", .icon = 'A',    .action_id = MENU_ACTION_BLUETOOTH},
    {.text = "Watchface", .icon = 'B',        .action_id = MENU_ACTION_WATCHFACE},
    {.text = "Sensors",   .icon = 'C',      .action_id = MENU_ACTION_SENSORS},
    {.text = "Demo 1",    .icon = 'D',  .action_id = MENU_ACTION_BLUETOOTH},
    {.text = "Demo 2",    .icon = 'E',    .action_id = MENU_ACTION_WATCHFACE},
    {.text = "Demo 3",    .icon = 'F',        .action_id = MENU_ACTION_SENSORS},
    {.text = "Demo 4",    .icon = 'G',    .action_id = MENU_ACTION_BLUETOOTH},
    {.text = "Demo 5",    .icon = 'H',        .action_id = MENU_ACTION_WATCHFACE},
    {.text = "Demo 6",    .icon = 'I',        .action_id = MENU_ACTION_SENSORS}
};

void mixel_layout_demo() {
    int count = sizeof(my_menu_items) / sizeof(my_menu_items[0]);

    // Blocks until user selects an option
    int selection = layouts_menu_scroll("App Menu", &Org_01, my_menu_items, count);

    // 3. Handle the returned ID
    switch(selection) {
        case MENU_ACTION_BLUETOOTH:
            // open bluetooth app
            break;
        case MENU_ACTION_WATCHFACE:
            // open watchface picker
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
    mixel_layout_demo();

    /*int artificial_h = 11;
    int artificial_m = 58;

    while (1) {
        lcd_clear();
        draw_face_chunky_digital(artificial_h, artificial_m);
        lcd_update();

        artificial_m++;
        if (artificial_m >= 60) {
            artificial_m = 0;
            artificial_h++;
            if (artificial_h >= 24) artificial_h = 0;
        }

        k_msleep(1000);
        }*/

    k_msleep(100000);
    return 0;
}

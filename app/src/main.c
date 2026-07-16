/*
 * Mounts a LittleFS file system on the external MX25R6435F flash and
 * increments a counter stored in a file every time the program runs.
 *
 * If the partition doesn't already hold a valid littlefs image (e.g. first
 * flash of a fresh chip), fs_mount() formats it automatically.
 */

/*
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/logging/log.h>
#include <stdint.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define PARTITION_NODE   DT_NODELABEL(lfs1)
#define COUNTER_FILE_PATH "/lfs1/boot_count.bin"

FS_FSTAB_DECLARE_ENTRY(PARTITION_NODE);

static int littlefs_mount(struct fs_mount_t *mp)
{
	int rc = fs_mount(mp);

	if (rc < 0) {
		LOG_ERR("Failed to mount %s: %d", mp->mnt_point, rc);
		return rc;
	}

	LOG_INF("%s mounted", mp->mnt_point);
	return 0;
}

static int read_and_increment_counter(uint32_t *out_value)
{
	struct fs_file_t file;
	uint32_t value = 0;
	ssize_t rc;

	fs_file_t_init(&file);

	rc = fs_open(&file, COUNTER_FILE_PATH, FS_O_CREATE | FS_O_RDWR);
	if (rc < 0) {
		LOG_ERR("Failed to open %s: %d", COUNTER_FILE_PATH, (int)rc);
		return (int)rc;
	}

	rc = fs_read(&file, &value, sizeof(value));
	if (rc < 0) {
		LOG_ERR("Failed to read counter: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}
	if (rc < (ssize_t)sizeof(value)) {
		value = 0;
	}

	value++;

	rc = fs_seek(&file, 0, FS_SEEK_SET);
	if (rc < 0) {
		LOG_ERR("Failed to seek: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}

	rc = fs_write(&file, &value, sizeof(value));
	if (rc < 0) {
		LOG_ERR("Failed to write counter: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}

	fs_close(&file);
	*out_value = value;
	return 0;
}

int main(void)
{
	struct fs_mount_t *mp = &FS_FSTAB_ENTRY(PARTITION_NODE);
	uint32_t boot_count;
	int rc;

	LOG_INF("MX25R6435F + LittleFS boot-counter test");

	rc = littlefs_mount(mp);
	if (rc < 0) {
		LOG_ERR("Cannot continue without a mounted file system");
		return 0;
	}

	rc = read_and_increment_counter(&boot_count);
	if (rc < 0) {
		LOG_ERR("Failed to update boot counter");
		return 0;
	}

	printk("Boot count: %u\n", boot_count);

	return 0;
}
*/

/*
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(display_test, LOG_LEVEL_INF);

#define DISP_WIDTH 128
#define DISP_HEIGHT 128
#define BYTES_PER_LINE (DISP_WIDTH / 8)

static uint8_t disp_buf[(DISP_WIDTH * DISP_HEIGHT) / 8];

int main(void)
{
    const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    if (!device_is_ready(display_dev)) {
        LOG_ERR("Display device not ready!");
        return -1;
    }

    LOG_INF("Display ready. Wiping uninitialized RAM...");

    struct display_buffer_descriptor full_screen_desc = {
        .pitch = DISP_WIDTH,
        .width = DISP_WIDTH,
        .height = DISP_HEIGHT,
        .buf_size = sizeof(disp_buf)
    };

    memset(disp_buf, 0x00, sizeof(disp_buf));
    display_write(display_dev, 0, 0, &full_screen_desc, disp_buf);

    k_msleep(100);


    LOG_INF("Beginning continuous loop test...");

    struct display_buffer_descriptor square_desc = {
        .pitch = DISP_WIDTH,
        .width = DISP_WIDTH,
        .height = 64,
        .buf_size = (DISP_WIDTH * 64) / 8
    };

    bool draw_square = true;

    while (1) {
        memset(disp_buf, 0x00, square_desc.buf_size);

        if (draw_square) {
            for (int i = 0; i < 64; i++) {
                memset(&disp_buf[(i * BYTES_PER_LINE) + 4], 0xFF, 8);
            }
            LOG_INF("Square ON");
        } else {
            LOG_INF("Square OFF (Blank)");
        }

        display_write(display_dev, 0, 32, &square_desc, disp_buf);

        draw_square = !draw_square;
        k_msleep(2000);
    }

    return 0;
}*/

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "haptics/haptics_hal.h"

#include "lcd/fonts/MonaSansDisplay_Medium8pt7b.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Org_01.h"
#include "lcd/fonts/IconFont12.h"

#include "lcd/mixel.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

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
}


void test_lcd_shapes() {
    // Clear the VRAM before drawing
    lcd_clear();

    // 1. Basic Pixels and Lines
    lcd_set_pixel(5, 5, 1);
    // Note: The header declares lcd_draw_line, but the implementation is named lcd_draw_fast_line.
    lcd_draw_fast_line(10, 5, 40, 25, 1);

    // 2. Standard Rectangles
    // Hollow rectangle
    lcd_draw_rect(50, 5, 30, 20, 1);
    // Solid filled rectangle
    lcd_fill_rect(85, 5, 30, 20, 1);

    // 3. Pattern Fills (Using the included dither patterns)
    lcd_fill_rect_pattern(10, 35, 30, 20, LCD_PATTERN_25);
    lcd_fill_rect_pattern(45, 35, 30, 20, LCD_PATTERN_50);
    lcd_fill_rect_pattern(80, 35, 30, 20, LCD_PATTERN_75);

    // 4. Circles
    // Hollow circle
    lcd_draw_circle(25, 80, 12, 1);
    // Solid filled circle
    lcd_fill_circle(60, 80, 12, 1);

    // 5. Rounded Rectangles
    // Hollow rounded rectangle
    lcd_draw_round_rect(85, 68, 30, 24, 12, 1);
    // Solid filled rounded rectangle
    lcd_fill_round_rect(10, 100, 40, 20, 8, 1);

    // Push the local VRAM buffer to the shared window
    lcd_update();
}

/*
// Configuration for the demo list
#define NUM_MENU_ITEMS 6
#define ROW_HEIGHT 30

void mixel_scrolling_demo(void) {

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

    char *icon_data[NUM_MENU_ITEMS] = {
        "I", "J", "K", "L", "M", "N"
    };

    // 1. ROOT CONTAINER (Full screen 128x128)
    mixel_node_init(&menu_root, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, NULL); //[cite: 2]

    // 2. STATIC CLIP WINDOW (The Viewport Mask)
    // Locked exactly at Y=16. clip=true ensures nothing draws outside this box.
    mixel_node_init(&clip_layer, 0, 17, 128, 112, true, NULL);
    mixel_node_add_child(&menu_root, &clip_layer);

    // 3. SCROLLABLE CONTAINER (The Moving Content)
    // Child of clip_layer. Starts at local Y=0, clip=false.
    mixel_node_init(&scroll_layer, 0, 1, 128, 112, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    // 4. Build the scrollable list hierarchy
    for (int i = 0; i < NUM_MENU_ITEMS; i++) {
        // Outline for the box
        mixel_node_init(&row_containers[i], 4, 4 + (i * ROW_HEIGHT), 120, 26, false, mixel_render_fill_rect_round);
        row_containers[i].user_data = (void *)1; // 0 = Black outline

        // Fixed Offsets: Set Y=6 and Y=7 so text is physically centered in the 26px box
        mixel_node_init(&row_icons[i], 7, 7, 12, 12, false, mixel_render_icon);
        row_icons[i].user_data = icon_data[i];

        mixel_node_init(&row_labels[i], 25, 11, 90, 16, false, mixel_render_label);
        row_labels[i].user_data = &label_data[i];

        mixel_node_add_child(&row_containers[i], &row_labels[i]);
        mixel_node_add_child(&row_containers[i], &row_icons[i]);
        mixel_node_add_child(&scroll_layer, &row_containers[i]);
    }

    // 5. STATIC MENU BAR
    // Uses the new mixel_render_fill_rect so the background is solid white (color 1)
    mixel_node_init(&top_menu_bar, 0, 0, 128, 16, false, mixel_render_fill_rect);
    top_menu_bar.user_data = (void *)1;
    mixel_node_add_child(&menu_root, &top_menu_bar);

    // Fixed Title Offset: Y=4 centers it perfectly in the 16px high menu bar
    static mixel_label_data_t title_data = {"App Menu", &Org_01, 0, 1};
    mixel_node_init(&menu_title, 5, 5, 60, 16, false, mixel_render_label);
    menu_title.user_data = &title_data;
    mixel_node_add_child(&top_menu_bar, &menu_title);

    // 6. RENDER LOOP
    int scroll_y = 0;
    int scroll_dir = -1;

    while (1) {
        lcd_clear(); //[cite: 1, 2]

        // Important: We ONLY animate the inner scroll layer, leaving the clip mask in place!
        scroll_layer.y = scroll_y;

        mixel_render_tree(&menu_root, 0, 0);

        lcd_update(); //[cite: 1, 2]

        scroll_y += scroll_dir;

        if (scroll_y < -60 || scroll_y > 10) {
            scroll_dir = -scroll_dir;
        }

        k_msleep(5);
    }
}*/

void mixel_render_icon(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    char *label = (char *)node->user_data;

    // Utilize the left-upper corner aligned font primitive
    lcd_draw_font_lc(abs_x, abs_y, label, &IconFont12, 0, 1); //[cite: 3, 4]
}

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
        lcd_fill_round_rect(abs_x + 2, abs_y + 2, 8, node->height - 4, node->height / 4, 0); //[cite: 3, 4]
    }
}

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include "lcd/lcd_hal.h" //[cite: 2]
#include "lcd/mixel.h"

// 1. Get the GPIO specifications directly from your DTS node labels
static const struct gpio_dt_spec btn_up = GPIO_DT_SPEC_GET(DT_NODELABEL(btn2), gpios);
static const struct gpio_dt_spec btn_down = GPIO_DT_SPEC_GET(DT_NODELABEL(btn1), gpios);
// static const struct gpio_dt_spec btn_select = GPIO_DT_SPEC_GET(DT_NODELABEL(your_select_btn), gpios);

#define NUM_MENU_ITEMS 6
#define ROW_HEIGHT 30

void mixel_scrolling_demo(void) {
    // 2. Initialize the Hardware Buttons
    if (!gpio_is_ready_dt(&btn_up) || !gpio_is_ready_dt(&btn_down)) {
        return; // Handle error: buttons not ready in device tree
    }
    gpio_pin_configure_dt(&btn_up, GPIO_INPUT);
    gpio_pin_configure_dt(&btn_down, GPIO_INPUT);
    // gpio_pin_configure_dt(&btn_select, GPIO_INPUT);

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

    char *icon_data[NUM_MENU_ITEMS] = {
        "I", "J", "K", "L", "M", "N"
    };

    // 1. ROOT CONTAINER (Not focusable)
    mixel_node_init(&menu_root, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL); //[cite: 2]

    // 2. STATIC CLIP WINDOW (Not focusable)
    mixel_node_init(&clip_layer, 0, 17, 128, 112, true, false, NULL);
    mixel_node_add_child(&menu_root, &clip_layer);

    // 3. SCROLLABLE CONTAINER (Not focusable)
    mixel_node_init(&scroll_layer, 0, 1, 128, 112, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    // 4. Build the scrollable list hierarchy
    for (int i = 0; i < NUM_MENU_ITEMS; i++) {
        // Outline for the box - MARKED AS FOCUSABLE (true) and uses the new row renderer
        mixel_node_init(&row_containers[i], 4, 4 + (i * ROW_HEIGHT), 120, 26, false, true, mixel_render_menu_row);
        row_containers[i].user_data = (void *)1;

        // Fixed Offsets: Set Y=6 and Y=7 so text is physically centered in the 26px box
        mixel_node_init(&row_icons[i], 12, 7, 12, 12, false, false, mixel_render_icon);
        row_icons[i].user_data = icon_data[i];

        mixel_node_init(&row_labels[i], 28, 11, 90, 16, false, false, mixel_render_label);
        row_labels[i].user_data = &label_data[i];

        mixel_node_add_child(&row_containers[i], &row_labels[i]);
        mixel_node_add_child(&row_containers[i], &row_icons[i]);
        mixel_node_add_child(&scroll_layer, &row_containers[i]);
    }

    // 5. STATIC MENU BAR
    mixel_node_init(&top_menu_bar, 0, 0, 128, 16, false, false, mixel_render_fill_rect);
    top_menu_bar.user_data = (void *)1;
    mixel_node_add_child(&menu_root, &top_menu_bar);

    static mixel_label_data_t title_data = {"App Menu", &Org_01, 0, 1};
    mixel_node_init(&menu_title, 5, 5, 60, 16, false, false, mixel_render_label);
    menu_title.user_data = &title_data;
    mixel_node_add_child(&top_menu_bar, &menu_title);

    // 6. INITIALIZE FOCUS
    // Flattens all nodes marked "focusable=true" into the navigation array
    mixel_ui_update_focus_list(&menu_root);

    // State tracking for button edge detection
    bool last_up_state = false;
    bool last_down_state = false;
    bool last_select_state = false;

    // 7. RENDER & HARDWARE CONTROL LOOP
    while (1) {
        // Note: GPIO_ACTIVE_LOW in DTS means get_dt returns 1 when physically pressed
        bool curr_up_state = gpio_pin_get_dt(&btn_up) == 1;
        bool curr_down_state = gpio_pin_get_dt(&btn_down) == 1;
        // bool curr_select_state = gpio_pin_get_dt(&btn_select) == 1;

        // Process UP button (Trigger on press edge)
        if (curr_up_state && !last_up_state) {
            mixel_ui_nav_prev();
        }

        // Process DOWN button (Trigger on press edge)
        if (curr_down_state && !last_down_state) {
            mixel_ui_nav_next();
        }

        /*
        // Process SELECT button
        if (curr_select_state && !last_select_state) {
            mixel_node_t *selected = mixel_ui_get_focused();
            if (selected) {
                // Do something based on what was selected!
            }
        }
        */

        // Save states for next loop
        last_up_state = curr_up_state;
        last_down_state = curr_down_state;
        // last_select_state = curr_select_state;

        // Auto-Scroll Logic: Keep the focused item inside the clip window
        mixel_node_t *focused_node = mixel_ui_get_focused();
        if (focused_node) {
            // Calculate where the focused node currently sits on the screen
            int screen_y = scroll_layer.y + focused_node->y;

            // If the item is above the viewport (0), push the scroll layer down
            if (screen_y < 0) {
                scroll_layer.y = -focused_node->y;
            }
            // If the item is below the viewport (112px height), push the scroll layer up
            else if (screen_y + focused_node->height > 112) {
                scroll_layer.y = 112 - (focused_node->y + focused_node->height);
            }
        }

        lcd_clear(); //[cite: 1, 2]

        // Traverse and render the tree
        mixel_render_tree(&menu_root, 0, 0);

        lcd_update(); //[cite: 1, 2]

        // Sleep to yield the thread and handle button debounce
        k_msleep(33);
    }
}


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


    lcd_clear();
    lcd_update();

    k_msleep(100);

    int artificial_h = 11;
    int artificial_m = 58;

    //test_lcd_shapes();

    mixel_scrolling_demo();

    lcd_fill_rect(0, 0, 128, 16, 1);
    lcd_draw_font_lc(5, 5, "What's up buttercup?", &Org_01, 0, 1);
    lcd_draw_font_lc(5, 60, "Hello, World!", &MonaSansDisplay_Medium8pt7b, 1, 1);
    lcd_draw_font_lc(5, 100, "QRSTUVWXYZ", &IconFont12, 1, 1);
    lcd_update();
    k_msleep(5000);
    haptics_play(&haptics_seq_escalate);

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
    }
    return 0;
}

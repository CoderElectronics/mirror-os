/*
 * Copyright (c) 2021 Nordic Semiconductor ASA
 * SPDX-License-Identifier: Apache-2.0
 */

/*#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, CONFIG_APP_LOG_LEVEL);

int main(void) {
  printk("Mirror OS\n");

  while (1) {
    printk("Loop running...\n");

    k_sleep(K_MSEC(2000));
  }

  return 0;
}*/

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

/*
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(display_test, LOG_LEVEL_INF);

#define DISP_WIDTH 128
#define DISP_HEIGHT 128
#define BYTES_PER_LINE (DISP_WIDTH / 8)

static uint8_t disp_buf[(DISP_WIDTH * DISP_HEIGHT) / 8];

int main(void)
{
    const struct device *gpio0_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    if (device_is_ready(gpio0_dev)) {
        gpio_pin_configure(gpio0_dev, 26, GPIO_OUTPUT_ACTIVE);
        LOG_INF("EMOD pin (P0.26) successfully driven HIGH.");
    } else {
        LOG_ERR("GPIO0 not ready, cannot drive EMOD!");
    }

    k_msleep(250);

    const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    if (!device_is_ready(display_dev)) {
        LOG_ERR("Display device not ready!");
        return -1;
    }

    LOG_INF("Wiping uninitialized RAM...");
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
}
*/

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(watch_face, LOG_LEVEL_INF);

#define DISP_WIDTH 128
#define DISP_HEIGHT 128

/* Allocate the global framebuffer in BSS (128x128 pixels = 2048 bytes) */
static uint8_t disp_buf[(DISP_WIDTH * DISP_HEIGHT) / 8];

/* ------------------------------------------------------------------
 * Zephyr Raw Framebuffer API
 * ------------------------------------------------------------------ */

static void lcd_clear(void) {
    memset(disp_buf, 0x00, sizeof(disp_buf)); // 0x00 is White on the LS0XX
}

static void set_pixel(int x, int y, int color) {
    // Bounds check
    if (x < 0 || x >= DISP_WIDTH || y < 0 || y >= DISP_HEIGHT) return;

    // Find exact byte and bit
    int byte_idx = (y * (DISP_WIDTH / 8)) + (x / 8);

    // LS0XX expects Least Significant Bit (LSB) first for X-axis pixels
    int bit_idx = (x % 8);

    if (color) {
        disp_buf[byte_idx] |= (1 << bit_idx);  // 1 = Black
    } else {
        disp_buf[byte_idx] &= ~(1 << bit_idx); // 0 = White
    }
}

static void lcd_fill_rect(int x, int y, int w, int h, int color) {
    for (int i = 0; i < w; i++) {
        for (int j = 0; j < h; j++) {
            set_pixel(x + i, y + j, color);
        }
    }
}

static void lcd_draw_rect(int x, int y, int w, int h, int color) {
    for (int i = 0; i < w; i++) {
        set_pixel(x + i, y, color);
        set_pixel(x + i, y + h - 1, color);
    }
    for (int j = 0; j < h; j++) {
        set_pixel(x, y + j, color);
        set_pixel(x + w - 1, y + j, color);
    }
}

/* ------------------------------------------------------------------
 * Mini 3x5 Font Engine for the Date Complication
 * ------------------------------------------------------------------ */

static void draw_mini_char(int x, int y, char c, int color) {
    uint8_t glyph[5] = {0};

    // Map numbers 0-9
    if (c >= '0' && c <= '9') {
        const uint8_t nums[10][5] = {
            {7,5,5,5,7}, {3,1,1,1,1}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
            {7,4,7,1,7}, {7,4,7,5,7}, {7,1,1,1,1}, {7,5,7,5,7}, {7,5,7,1,7}
        };
        memcpy(glyph, nums[c - '0'], 5);
    }
    // Map uppercase letters A-Z
    else if (c >= 'A' && c <= 'Z') {
        const uint8_t letters[26][5] = {
            {7,5,7,5,5}, {6,5,7,5,6}, {7,4,4,4,7}, {6,5,5,5,6}, {7,4,6,4,7}, // A-E
            {7,4,6,4,4}, {7,4,5,5,7}, {5,5,7,5,5}, {7,2,2,2,7}, {3,1,1,5,7}, // F-J
            {5,5,6,5,5}, {4,4,4,4,7}, {5,7,5,5,5}, {7,5,5,5,5}, {7,5,5,5,7}, // K-O
            {7,5,7,4,4}, {7,5,5,7,3}, {7,5,7,6,5}, {7,4,7,1,7}, {7,2,2,2,2}, // P-T
            {5,5,5,5,7}, {5,5,5,5,2}, {5,5,5,7,5}, {5,5,2,5,5}, {5,5,2,2,2}, // U-Y
            {7,1,2,4,7}                                                      // Z
        };
        memcpy(glyph, letters[c - 'A'], 5);
    } else {
        return; // Space or unsupported character
    }

    // Draw the 3x5 glyph to the screen buffer
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (glyph[row] & (1 << (2 - col))) {
                set_pixel(x + col, y + row, color);
            }
        }
    }
}

static void lcd_draw_text(int x, int y, const char *str, int color) {
    int cursor_x = x;
    while (*str) {
        draw_mini_char(cursor_x, y, *str, color);
        cursor_x += 4; // 3 pixels for the character + 1 pixel of spacing
        str++;
    }
}

/* ------------------------------------------------------------------
 * Hardware Display Push
 * ------------------------------------------------------------------ */

static void lcd_display(const struct device *dev) {
    struct display_buffer_descriptor buf_desc = {
        .pitch = DISP_WIDTH,
        .width = DISP_WIDTH,
        .height = DISP_HEIGHT,
        .buf_size = sizeof(disp_buf)
    };
    /* X offset must ALWAYS be 0 for the Sharp LS0XX driver */
    display_write(dev, 0, 0, &buf_desc, disp_buf);
}

/* ------------------------------------------------------------------
 * Huge Blocky Font Engine (For Time)
 * ------------------------------------------------------------------ */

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

/* ------------------------------------------------------------------
 * The Watch Face
 * ------------------------------------------------------------------ */

void draw_face_chunky_digital(int h, int m) {
    // 1. High-Contrast Split Screen
    lcd_fill_rect(0, 0, 128, 64, 1);  // Black top half
    lcd_fill_rect(0, 64, 128, 64, 0); // White bottom half

    // 2. Format 12-Hour Time
    int display_h = h % 12;
    if (display_h == 0) display_h = 12;

    int h_tens = display_h / 10;
    int h_ones = display_h % 10;
    int m_tens = m / 10;
    int m_ones = m % 10;

    // 3. Draw Hours (White on Black)
    if (h_tens > 0) {
        draw_huge_digit(24, 5, h_tens, 0);
    }
    draw_huge_digit(71, 5, h_ones, 0);

    // 4. Draw Minutes (Black on White)
    draw_huge_digit(24, 68, m_tens, 1);
    draw_huge_digit(71, 68, m_ones, 1);

    // 5. AM/PM Indicator
    if (h >= 12) {
        lcd_fill_rect(112, 10, 8, 8, 0); // Solid White dot for PM
    } else {
        lcd_draw_rect(112, 10, 8, 8, 0); // Hollow dot for AM
    }

    // 6. Center Date Complication
    lcd_fill_rect(34, 58, 60, 13, 1);
    lcd_draw_rect(34, 58, 60, 13, 0);

    // Draw the date text using our custom mini font
    lcd_draw_text(46, 62, "OCT 14", 0);
}

/* ------------------------------------------------------------------
 * Main Application Loop
 * ------------------------------------------------------------------ */

int main(void) {
    k_msleep(250); // Give the display logic time to power up

    const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    if (!device_is_ready(display_dev)) {
        LOG_ERR("Display device not ready!");
        return -1;
    }

    LOG_INF("Display ready. Wiping uninitialized RAM...");
    lcd_clear();
    lcd_display(display_dev);
    k_msleep(100);

    // Starting at an artificial time (11:58 AM)
    int artificial_h = 11;
    int artificial_m = 58;

    while (1) {
        lcd_clear();
        draw_face_chunky_digital(artificial_h, artificial_m);
        lcd_display(display_dev);

        // Fast forward time: Update 1 minute per tick so you can see it roll over
        artificial_m++;
        if (artificial_m >= 60) {
            artificial_m = 0;
            artificial_h++;
            if (artificial_h >= 24) artificial_h = 0;
        }

        k_msleep(1000); // 1-second artificial ticks
    }
    return 0;
}

#include "lcd_hal.h"
#include "lcd_vcom.h"

#include <sys/_intsup.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include <stdlib.h>

LOG_MODULE_REGISTER(lcd_hal, LOG_LEVEL_INF);

static uint8_t disp_buf[(DISP_WIDTH * DISP_HEIGHT) / 8];
static const struct device *display_dev = NULL;

/* setup the LCD device handle */
const struct device *lcd_init(void) {
    if (!lcd_vcom_init()) {
        LOG_ERR("LCD VCOM failed");
        return NULL;
    }

    display_dev = DEVICE_DT_GET(DT_NODELABEL(ls0xx_disp));

    if (!display_dev) {
        LOG_ERR("LS0XX not found");
        return NULL;
    } else if (!device_is_ready(display_dev)) {
        LOG_ERR("LS0XX not ready");
        return NULL;
    }

    lcd_clear(0);
    lcd_update();

    LOG_INF("LCD init done");
    return display_dev;
}

const struct device *lcd_handle(void) {
    return display_dev;
}

uint8_t* lcd_buff_handle(void) {
    return disp_buf;
}

/* clear the framebuffer */
void lcd_clear(int color) {
    memset(disp_buf, color == 0 ? 0xFF : 0x00, sizeof(disp_buf));
}

/* update the display with the framebuffer */
void lcd_update(void) {
    if (!display_dev) return;

    struct display_buffer_descriptor buf_desc = {
        .pitch = DISP_WIDTH,
        .width = DISP_WIDTH,
        .height = DISP_HEIGHT,
        .buf_size = sizeof(disp_buf)
    };

    display_write(display_dev, 0, 0, &buf_desc, disp_buf);
}

void lcd_update_area(const uint16_t x, const uint16_t y, const uint16_t w, const uint16_t h) {
    if (!display_dev) return;

    struct display_buffer_descriptor buf_desc = {
        .pitch = DISP_WIDTH,
        .width = w,
        .height = h,
        .buf_size = sizeof(disp_buf)
    };

    // Note: Some Zephyr drivers require the buffer pointer to be offset to the
    // exact starting byte, but standard display_write uses the pitch and x/y
    // offsets to index the buffer correctly.
    display_write(display_dev, x, y, &buf_desc, disp_buf);
}

/* experimental clipping functionality */
static int clip_x1 = 0, clip_y1 = 0;
static int clip_x2 = DISP_WIDTH, clip_y2 = DISP_HEIGHT;

void lcd_set_clip(int x, int y, int w, int h) {
    clip_x1 = x; clip_y1 = y;
    clip_x2 = x + w; clip_y2 = y + h;
}

/* the key functions for the rest of GUI rendering */
void lcd_set_pixel(int x, int y, int color) {
    if ((unsigned)x >= DISP_WIDTH || (unsigned)y >= DISP_HEIGHT) return;
    if (x < clip_x1 || x >= clip_x2 || y < clip_y1 || y >= clip_y2) return;

    // Calculate the row offset based on the actual display width
    int byte_idx = (y * (DISP_WIDTH / 8)) + (x >> 3);
    uint8_t bit_mask = 1 << (x & 7);

    if (!color) {
        disp_buf[byte_idx] |= bit_mask;
    } else {
        disp_buf[byte_idx] &= ~bit_mask;
    }
}

/**
 * Returns the pixel color at the given coordinates (0 = black, 1 = white).
 *
 * @param x The x-coordinate of the pixel.
 * @param y The y-coordinate of the pixel.
 * @return The pixel color (0 = black, 1 = white), or -1 if the coordinates are out of bounds.
 */
int lcd_get_pixel(int x, int y) {
    if ((unsigned)x >= DISP_WIDTH || (unsigned)y >= DISP_HEIGHT) return -1;

    int byte_idx = (y * (DISP_WIDTH / 8)) + (x >> 3);
    return (disp_buf[byte_idx] >> (x & 7)) & 1;
}

#ifndef LCD_HAL_H
#define LCD_HAL_H

#include <zephyr/device.h>

/* these are used in the get_pixel and set_pixel functions,
    make sure to change these if using somewhere else */
#define DISP_WIDTH 128
#define DISP_HEIGHT 128

const struct device *lcd_init(void);
const struct device *lcd_handle(void);

void lcd_clear(int color);
void lcd_update(void);
void lcd_update_area(const uint16_t x, const uint16_t y, const uint16_t w, const uint16_t h);
void lcd_set_clip(int x, int y, int w, int h);
void lcd_set_pixel(int x, int y, int color);

#endif

#pragma once

#ifndef LCD_SIM
#include <zephyr/device.h>
#else
#include <stdint.h>
#endif

/* font metadata */
typedef struct {
    uint16_t bitmapOffset;     // Pointer into GFXfont->bitmap
    uint8_t  width;            // Bitmap width in pixels
    uint8_t  height;           // Bitmap height in pixels
    uint8_t  xAdvance;         // Distance to advance cursor on x-axis
    int8_t   xOffset;          // X dist from cursor pos to UL corner
    int8_t   yOffset;          // Y dist from cursor pos to UL corner
} GFXglyph;

typedef struct {
    const uint8_t  *bitmap;    // Glyph bitmaps, concatenated
    const GFXglyph *glyph;     // Glyph array
    uint16_t first;            // ASCII value of first character
    uint16_t last;             // ASCII value of last character
    uint8_t  yAdvance;         // Distance to advance cursor on y-axis (newline)
} GFXfont;

/* func prototypes */
void lcd_rotate_point(int16_t *x0, int16_t *y0, int16_t angleDeg);
void lcd_draw_fast_line(int x0, int y0, int x1, int y1, int color);
void lcd_draw_rect(int x, int y, int w, int h, int color);
void lcd_fill_rect(int x, int y, int w, int h, int color);
void lcd_draw_circle(int x0, int y0, int r, int color);
void lcd_fill_circle(int x0, int y0, int r, int color);
void lcd_draw_round_rect(int x, int y, int w, int h, int r, int color);
void lcd_fill_round_rect(int x, int y, int w, int h, int r, int color);
void lcd_fill_rect_pattern(int x, int y, int w, int h, const uint8_t *pattern);
void lcd_draw_rect_rotated(int cenX, int cenY, int w, int h, int angleDeg, int color);
void lcd_draw_char(int x, int y, unsigned char c, const GFXfont *font, int color, uint8_t size);
void lcd_draw_char_lc(int x, int y, unsigned char c, const GFXfont *font, int color, uint8_t size);
void lcd_draw_font(int x, int y, const char *str, const GFXfont *font, int color, uint8_t size);
void lcd_draw_font_lc(int x, int y, const char *str, const GFXfont *font, int color, uint8_t size);
void lcd_get_font_bounds(const char *str, const GFXfont *font, int x, int y, uint8_t size, int *x1, int *y1, int *w, int *h);
void lcd_get_font_bounds_lc(const char *str, const GFXfont *font, int x, int y, uint8_t size, int *x1, int *y1, int *w, int *h);
void lcd_draw_bitmap(int x, int y, const uint8_t *bitmap, uint8_t w, uint8_t h, int color);

extern const uint8_t LCD_PATTERN_25[8];
extern const uint8_t LCD_PATTERN_50[8];
extern const uint8_t LCD_PATTERN_75[8];

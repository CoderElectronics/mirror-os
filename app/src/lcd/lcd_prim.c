#include "lcd_prim.h"
#include "lcd_hal.h"

#include <sys/_intsup.h>
#include <stdlib.h>
#include <math.h>

#ifndef min
    #define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

#ifndef _swap_int16_t
    #define _swap_int16_t(a, b)  \
    {                            \
        int16_t t = a;           \
        a = b;                   \
        b = t;                   \
    }
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void lcd_rotate_point(int16_t *x0, int16_t *y0, int16_t angleDeg) {
    float angleRad = angleDeg * ((float)M_PI / 180.0f);

    float s = sinf(angleRad);
    float c = cosf(angleRad);

    float x = (float)(*x0);
    float y = (float)(*y0);

    *x0 = (int16_t)((x * c) - (y * s));
    *y0 = (int16_t)((x * s) + (y * c));
}

/* uses Bresenham's algorithm - thx wikpedia */
void lcd_draw_fast_line(int x0, int y0, int x1, int y1, int color) {
    int16_t steep = abs(y1 - y0) > abs(x1 - x0);
    if (steep) {
        _swap_int16_t(x0, y0);
        _swap_int16_t(x1, y1);
    }

    if (x0 > x1) {
        _swap_int16_t(x0, x1);
        _swap_int16_t(y0, y1);
    }

    int16_t dx, dy;
    dx = x1 - x0;
    dy = abs(y1 - y0);

    int16_t err = dx / 2;
    int16_t ystep;

    if (y0 < y1) {
        ystep = 1;
    } else {
        ystep = -1;
    }

    for (; x0 <= x1; x0++) {
        if (steep) {
            lcd_set_pixel(y0, x0, color);
        } else {
            lcd_set_pixel(x0, y0, color);
        }

        err -= dy;

        if (err < 0) {
            y0 += ystep;
            err += dx;
        }
    }
}

/* fast rect using existing line algorithms */
void lcd_draw_rect(int x, int y, int w, int h, int color) {
    lcd_draw_fast_line(x, y, x + w - 1, y, color);
    lcd_draw_fast_line(x, y + h - 1, x + w - 1, y + h - 1, color);
    lcd_draw_fast_line(x, y, x, y + h - 1, color);
    lcd_draw_fast_line(x + w - 1, y, x + w - 1, y + h - 1, color);
}

/* fast fill rect using existing line algorithms */
void lcd_fill_rect(int x, int y, int w, int h, int color) {
    for (int16_t i = x; i < x + w; i++) {
        lcd_draw_fast_line(i, y, i, y + h - 1, color);
    }
}

/* circle from Ada GFX */
void lcd_draw_circle(int x0, int y0, int r, int color) {
    int16_t f = 1 - r;
    int16_t ddF_x = 1;
    int16_t ddF_y = -2 * r;
    int16_t x = 0;
    int16_t y = r;

    lcd_set_pixel(x0, y0 + r, color);
    lcd_set_pixel(x0, y0 - r, color);
    lcd_set_pixel(x0 + r, y0, color);
    lcd_set_pixel(x0 - r, y0, color);

    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }
        x++;
        ddF_x += 2;
        f += ddF_x;

        lcd_set_pixel(x0 + x, y0 + y, color);
        lcd_set_pixel(x0 - x, y0 + y, color);
        lcd_set_pixel(x0 + x, y0 - y, color);
        lcd_set_pixel(x0 - x, y0 - y, color);
        lcd_set_pixel(x0 + y, y0 + x, color);
        lcd_set_pixel(x0 - y, y0 + x, color);
        lcd_set_pixel(x0 + y, y0 - x, color);
        lcd_set_pixel(x0 - y, y0 - x, color);
    }
}

void lcd_fill_circle_helper(int x0, int y0, int r, uint8_t corners, int16_t delta, uint16_t color) {
    int16_t f = 1 - r;
    int16_t ddF_x = 1;
    int16_t ddF_y = -2 * r;
    int16_t x = 0;
    int16_t y = r;
    int16_t px = x;
    int16_t py = y;

    delta++;

    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }

        x++;
        ddF_x += 2;
        f += ddF_x;

        if (x < (y + 1)) {
            if (corners & 1) {
                lcd_draw_fast_line(x0 + x, y0 - y, x0 + x, y0 - y + (2 * y + delta) - 1, color);
            }

            if (corners & 2) {
                lcd_draw_fast_line(x0 - x, y0 - y, x0 - x, y0 - y + (2 * y + delta) - 1, color);
            }
        }

        if (y != py) {
            if (corners & 1) {
                lcd_draw_fast_line(x0 + py, y0 - px, x0 + py, y0 - px + (2 * px + delta) - 1, color);
            }

            if (corners & 2) {
                lcd_draw_fast_line(x0 - py, y0 - px, x0 - py, y0 - px + (2 * px + delta) - 1, color);
            }
            py = y;
        }

        px = x;
    }
}

void lcd_draw_circle_helper(int x0, int y0, int r, uint8_t cornername, int color) {
    int16_t f = 1 - r;
    int16_t ddF_x = 1;
    int16_t ddF_y = -2 * r;
    int16_t x = 0;
    int16_t y = r;

    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }

        x++;
        ddF_x += 2;
        f += ddF_x;

        if (cornername & 0x4) {
            lcd_set_pixel(x0 + x, y0 + y, color);
            lcd_set_pixel(x0 + y, y0 + x, color);
        }
        if (cornername & 0x2) {
            lcd_set_pixel(x0 + x, y0 - y, color);
            lcd_set_pixel(x0 + y, y0 - x, color);
        }
        if (cornername & 0x8) {
            lcd_set_pixel(x0 - y, y0 + x, color);
            lcd_set_pixel(x0 - x, y0 + y, color);
        }
        if (cornername & 0x1) {
            lcd_set_pixel(x0 - y, y0 - x, color);
            lcd_set_pixel(x0 - x, y0 - y, color);
        }
    }
}

void lcd_fill_circle(int x0, int y0, int r, int color) {
    lcd_draw_fast_line(x0, y0 - r, x0, y0 + r, color);
    lcd_fill_circle_helper(x0, y0, r, 3, 0, color);
}

/* round rects from Ada GFX just use circle helper and line */
void lcd_draw_round_rect(int x, int y, int w, int h, int r, int color) {
    int16_t max_radius = ((w < h) ? w : h) / 2;
    if (r > max_radius) r = max_radius;

    lcd_draw_fast_line(x + r, y, (x + r) + (w - 2 * r) - 1, y, color); // top
    lcd_draw_fast_line(x + r, y + h - 1, (x + r) + (w - 2 * r) - 1, y + h - 1, color); // bottom

    lcd_draw_fast_line(x, y + r, x, y + r + (h - 2 * r) - 1, color);
    lcd_draw_fast_line(x + w - 1, y + r, x + w - 1, (y + r) + (h - 2 * r) - 1, color);

    lcd_draw_circle_helper(x + r, y + r, r, 1, color);
    lcd_draw_circle_helper(x + w - r - 1, y + r, r, 2, color);
    lcd_draw_circle_helper(x + w - r - 1, y + h - r - 1, r, 4, color);
    lcd_draw_circle_helper(x + r, y + h - r - 1, r, 8, color);
}

void lcd_fill_round_rect(int x, int y, int w, int h, int r, int color) {
    int16_t max_radius = ((w < h) ? w : h) / 2;
    if (r > max_radius) r = max_radius;

    lcd_fill_rect(x + r, y, w - 2 * r, h, color);

    lcd_fill_circle_helper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, color);
    lcd_fill_circle_helper(x + r, y + r, r, 2, h - 2 * r - 1, color);
}

/* checkerboard patterns to simulate greyscale */
const uint8_t LCD_PATTERN_25[8] = { 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 };
const uint8_t LCD_PATTERN_50[8] = { 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55 };
const uint8_t LCD_PATTERN_75[8] = { 0x77, 0xFF, 0xDD, 0xFF, 0x77, 0xFF, 0xDD, 0xFF };

void lcd_fill_rect_pattern(int x, int y, int w, int h, const uint8_t *pattern) {
    for (int j = y; j < y + h; j++) {
        uint8_t pattern_row = pattern[j % 8];
        for (int i = x; i < x + w; i++) {
            int bit = (pattern_row >> (7 - (i % 8))) & 1;
            lcd_set_pixel(i, j, bit);
        }
    }
}

/* rotated rects because why not... */
void lcd_draw_rect_rotated(int cenX, int cenY, int w, int h, int angleDeg, int color) {
  if (w < 1 || h < 1) return;

  int16_t W = w - 1;
  int16_t H = h - 1;
  int16_t halfW = (W / 2);
  int16_t halfH = (H / 2);
  int16_t x0 = W - halfW;
  int16_t y0 = H - halfH;
  int16_t x1 = -halfW;
  int16_t y1 = H - halfH;
  int16_t x2 = -halfW;
  int16_t y2 = -halfH;
  int16_t x3 = W - halfW;
  int16_t y3 = -halfH;

  lcd_rotate_point(&x0, &y0, angleDeg);
  lcd_rotate_point(&x1, &y1, angleDeg);
  lcd_rotate_point(&x2, &y2, angleDeg);
  lcd_rotate_point(&x3, &y3, angleDeg);

  x0 += cenX;
  x1 += cenX;
  x2 += cenX;
  x3 += cenX;
  y0 += cenY;
  y1 += cenY;
  y2 += cenY;
  y3 += cenY;

  lcd_draw_fast_line(x0, y0, x1, y1, color);
  lcd_draw_fast_line(x1, y1, x2, y2, color);
  lcd_draw_fast_line(x2, y2, x3, y3, color);
  lcd_draw_fast_line(x3, y3, x0, y0, color);
}

/* all the font rendering crap goes here: */
void lcd_draw_char(int x, int y, unsigned char c, const GFXfont *font, int color, uint8_t size) {
    if (c < font->first || c > font->last) return;

    c -= font->first;

    const GFXglyph *glyph = &font->glyph[c];
    const uint8_t *bitmap = font->bitmap;

    uint16_t bo = glyph->bitmapOffset;
    uint8_t  w  = glyph->width;
    uint8_t  h  = glyph->height;
    int8_t   xo = glyph->xOffset;
    int8_t   yo = glyph->yOffset;

    uint8_t bits = 0, bit = 0;

    for (uint8_t yy = 0; yy < h; yy++) {
        for (uint8_t xx = 0; xx < w; xx++) {
            if (!(bit++ & 7)) {
                bits = bitmap[bo++];
            }
            if (bits & 0x80) {
                if (size == 1) {
                    lcd_set_pixel(x + xo + xx, y + yo + yy, color);
                } else {
                    lcd_fill_rect(x + (xo + xx) * size, y + (yo + yy) * size, size, size, color);
                }
            }
            bits <<= 1;
        }
    }
}

void lcd_draw_font(int x, int y, const char *str, const GFXfont *font, int color, uint8_t size) {
    if (!font || !str) return;

    int cursor_x = x;
    int cursor_y = y;

    while (*str) {
        unsigned char c = *str++;

        if (c == '\n') {
            cursor_x = x;
            cursor_y += font->yAdvance * size;
            continue;
        }

        lcd_draw_char(cursor_x, cursor_y, c, font, color, size);

        if (c >= font->first && c <= font->last) {
            cursor_x += font->glyph[c - font->first].xAdvance * size;
        }
    }
}

/* left upper corner aligned for my stupid brain */
void lcd_draw_font_lc(int x, int y, const char *str, const GFXfont *font, int color, uint8_t size) {
    int ref_char = 'A';

    if (ref_char < font->first || ref_char > font->last) {
        ref_char = font->first;
    }

    const GFXglyph *glyph = &font->glyph[ref_char - font->first];

    lcd_draw_font(x, y - (glyph->yOffset * size), str, font, color, size);
}

void lcd_get_font_bounds(const char *str, const GFXfont *font, int x, int y, uint8_t size, int *x1, int *y1, int *w, int *h) {
    int cursor_x = x;
    int cursor_y = y;
    int min_x = 10000, min_y = 10000, max_x = -10000, max_y = -10000;

    while (*str) {
        unsigned char c = *str++;

        if (c == '\n') {
            cursor_x = x;
            cursor_y += font->yAdvance * size;
            continue;
        }

        if (c >= font->first && c <= font->last) {
            const GFXglyph *glyph = &font->glyph[c - font->first];

            int char_x1 = cursor_x + glyph->xOffset * size;
            int char_y1 = cursor_y + glyph->yOffset * size;
            int char_x2 = char_x1 + glyph->width * size;
            int char_y2 = char_y1 + glyph->height * size;

            if (char_x1 < min_x) min_x = char_x1;
            if (char_y1 < min_y) min_y = char_y1;
            if (char_x2 > max_x) max_x = char_x2;
            if (char_y2 > max_y) max_y = char_y2;

            cursor_x += glyph->xAdvance * size;
        }
    }

    if (min_x < 10000) {
        *x1 = min_x;
        *y1 = min_y;
        *w  = max_x - min_x;
        *h  = max_y - min_y;
    } else {
        *x1 = 0; *y1 = 0; *w = 0; *h = 0;
    }
}

void lcd_get_font_bounds_lc(const char *str, const GFXfont *font, int x, int y, uint8_t size, int *x1, int *y1, int *w, int *h) {
    int ref_char = 'A';
    if (ref_char < font->first || ref_char > font->last) {
        ref_char = font->first;
    }

    lcd_get_font_bounds(str, font, x, y - (font->glyph[ref_char - font->first].yOffset * size), size, x1, y1, w, h);
}

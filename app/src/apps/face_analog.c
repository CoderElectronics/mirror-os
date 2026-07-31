#include <stdbool.h>
#include <math.h>
#include <stdio.h>

#include <lcd/lcd_prim.h>
#include <lcd/fonts/Org_01.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/**
 * Draws an analog clock face with square-wrapped ticks.
 *
 * @param h Hours (0-23 or 0-11)
 * @param m Minutes (0-59)
 * @param s Seconds (0-59)
 * @param show_seconds Boolean to enable/disable the second hand
 */
void face_analog(int h, int m, int s, bool show_seconds) {
    int cx = 64;
    int cy = 64;
    int radius = 63;

    for (int i = 0; i < 60; i++) {
        float angleRad = (i * 6.0f) * ((float)M_PI / 180.0f);
        float dir_x = sinf(angleRad);
        float dir_y = -cosf(angleRad);

        float abs_x = (dir_x < 0) ? -dir_x : dir_x;
        float abs_y = (dir_y < 0) ? -dir_y : dir_y;
        float max_dir = (abs_x > abs_y) ? abs_x : abs_y;

        float edge_x = (dir_x / max_dir) * radius;
        float edge_y = (dir_y / max_dir) * radius;

        float tick_len = (i % 5 == 0) ? 8.0f : 3.0f;

        float inner_x = edge_x - (dir_x * tick_len);
        float inner_y = edge_y - (dir_y * tick_len);

        lcd_draw_fast_line(cx + (int)inner_x, cy + (int)inner_y,
                           cx + (int)edge_x, cy + (int)edge_y, 0);

        if (i % 5 == 0) {
            int hr_num = (i == 0) ? 12 : (i / 5);
            char hr_str[4];
            snprintf(hr_str, sizeof(hr_str), "%d", hr_num);

            float text_inset = 15.0f;
            float text_center_x = edge_x - (dir_x * text_inset);
            float text_center_y = edge_y - (dir_y * text_inset);

            int bx, by, bw, bh;
            lcd_get_font_bounds_lc(hr_str, &Org_01, 0, 0, 1, &bx, &by, &bw, &bh);

            int text_x = cx + (int)text_center_x - (bw / 2);
            int text_y = cy + (int)text_center_y - (bh / 2);

            lcd_draw_font_lc(text_x, text_y, hr_str, &Org_01, 0, 1);
        }
    }

    int sec_angle = s * 6;
    int min_angle = m * 6;
    int hr_angle = (h % 12) * 30 + (m * 30) / 60;

    for (int16_t w = -2; w <= 2; w++) {
        int16_t bx = w;
        int16_t by = 0;
        int16_t tx = w / 2;
        int16_t ty = -35;

        lcd_rotate_point(&bx, &by, hr_angle);
        lcd_rotate_point(&tx, &ty, hr_angle);
        lcd_draw_fast_line(cx + bx, cy + by, cx + tx, cy + ty, 0);
    }

    for (int16_t w = -1; w <= 1; w++) {
        int16_t x = w;
        int16_t y = -52; // Length
        lcd_rotate_point(&x, &y, min_angle);
        lcd_draw_fast_line(cx, cy, cx + x, cy + y, 0);
    }

    if (show_seconds) {
        int16_t sx = 0, sy = -60;
        lcd_rotate_point(&sx, &sy, sec_angle);
        lcd_draw_fast_line(cx, cy, cx + sx, cy + sy, 0);
    }

    lcd_fill_circle(cx, cy, 4, 0);
    if (show_seconds) {
        lcd_fill_circle(cx, cy, 1, 1);
    }
}

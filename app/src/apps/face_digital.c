#include <lcd/lcd_prim.h>
#include <lcd/fonts/Org_01.h>

static void draw_digit(int x, int y, int digit, int color) {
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

/**
 * Draws a digital face with the current time.
 *
 * @param h Hours (0-23 or 0-11)
 * @param m Minutes (0-59)
 * @param s Not used
 * @param show_seconds Not used
 */
void face_digital(int h, int m, int s, bool show_seconds) {
    lcd_fill_rect(0, 0, 128, 64, 1);
    lcd_fill_rect(0, 64, 128, 64, 0);

    int display_h = h % 12;
    if (display_h == 0) display_h = 12;

    int h_tens = display_h / 10;
    int h_ones = display_h % 10;
    int m_tens = m / 10;
    int m_ones = m % 10;

    if (h_tens > 0) {
        draw_digit(24, 5, h_tens, 0);
    }
    draw_digit(71, 5, h_ones, 0);
    draw_digit(24, 68, m_tens, 1);
    draw_digit(71, 68, m_ones, 1);

    if (h >= 12) {
        lcd_fill_rect(112, 10, 8, 8, 0);
    } else {
        lcd_draw_rect(112, 10, 8, 8, 0);
    }

    lcd_fill_rect(34, 58, 60, 13, 1);
    lcd_draw_rect(34, 58, 60, 13, 0);

    lcd_draw_font_lc(46, 62, "OCT 14", &Org_01, 0, 1);
}

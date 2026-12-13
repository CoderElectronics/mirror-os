#include "boot_anim.h"

#include <math.h>

#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Org_01.h"

#define INK 1

/* timeline, ms */
#define T_MIRROR     500  /* first mirror appears, then one every T_MIRROR_GAP */
#define T_MIRROR_GAP 300
#define T_BEAM       1250 /* beam enters from the left */
#define T_LAND       2850 /* beam reaches the floor */
#define T_BOLD       3350 /* beam has thickened into the logo */
#define T_REFL       4050 /* reflection has settled */
#define T_TEXT       3600 /* text fades in mirrored, */
#define T_FLIP       3850 /* then turns round */
#define T_FLIP_END   4450
#define T_GLINT      4600
#define T_GLINT_END  5700

/* beam path: entry point, four mirrors, landing point on the floor */
#define N_PTS 6
static float px[N_PTS], py[N_PTS], len_to[N_PTS], floor_y, now;

/* how plot() draws: dithered alpha, and optionally reflected in the floor */
static float alpha, ripple;
static bool reflect;

static float prog(float a, float b) {
    float u = (now - a) / (b - a);
    return u < 0 ? 0 : (u > 1 ? 1 : u);
}

static float smooth(float u) {
    return u * u * (3 - 2 * u);
}

/* 4x4 ordered dither, turns alpha into a pixel density that is stable between frames */
static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

static void plot(float x, float y) {
    float a = alpha;

    if (reflect) {
        float depth = (floor_y - y) * 0.5f; /* squashed, as seen at an angle */
        y = floor_y + 1 + depth;
        a *= 1 - depth / 30;                /* fades away from the floor */
        x += ripple * sinf(y * 0.9f - now * 0.011f);
    }

    int ix = (int)lroundf(x), iy = (int)lroundf(y);
    if (bayer[(iy & 3) * 4 + (ix & 3)] < a * 16) {
        lcd_set_pixel(ix, iy, INK);
    }
}

/* draws the path from distance s0 to s1 along it, r is the stroke radius (0 = 1 px) */
static void stroke(float s0, float s1, float r) {
    int ir = (int)ceilf(r);

    for (int i = 0; i < N_PTS - 1; i++) {
        float seg = len_to[i + 1] - len_to[i];
        for (float d = fmaxf(s0 - len_to[i], 0); d <= fminf(s1 - len_to[i], seg); d += 0.5f) {
            float x = px[i] + (px[i + 1] - px[i]) * d / seg;
            float y = py[i] + (py[i + 1] - py[i]) * d / seg;
            for (int dy = -ir; dy <= ir; dy++) {
                for (int dx = -ir; dx <= ir; dx++) {
                    if (dx * dx + dy * dy <= r * r + r * 0.6f) {
                        plot(x + dx, y + dy);
                    }
                }
            }
        }
    }
}

/* when the beam reaches path point i */
static float hit_time(int i) {
    return T_BEAM + (T_LAND - T_BEAM) * len_to[i] / len_to[N_PTS - 1];
}

/* an expanding ring where the beam bounces */
static void flash(float x, float y, float t0) {
    float u = prog(t0, t0 + 300);
    if (u > 0 && u < 1) {
        lcd_draw_circle((int)x, (int)y, 2 + (int)(6 * u), INK);
    }
}

/*
 * Mirror on path point i. Its surface is square to the bisector of the incoming and outgoing
 * beam (law of reflection). It grows in spinning, snaps to that angle with a small overshoot
 * 150 ms before the beam arrives, and shrinks away while the logo forms.
 */
static void mirror(int i) {
    float in = atan2f(py[i] - py[i - 1], px[i] - px[i - 1]);
    float out = atan2f(py[i + 1] - py[i], px[i + 1] - px[i]);
    float t_in = T_MIRROR + (i - 1) * T_MIRROR_GAP;

    float grow = 1 - powf(1 - prog(t_in, t_in + 300), 3);
    float half = 6 * grow * (1 - smooth(prog(T_LAND, T_BOLD - 100)));
    if (half < 0.5f) {
        return;
    }

    float u = prog(t_in, hit_time(i) - 150) - 1;
    float settle = 1 + 2.9f * u * u * u + 1.9f * u * u; /* ease out with overshoot */
    float a = (in + out) / 2 + (1 - settle) * (i & 1 ? -1.6f : 1.6f);

    float dx = cosf(a) * half, dy = sinf(a) * half;
    lcd_draw_fast_line((int)lroundf(px[i] - dx), (int)lroundf(py[i] - dy),
                       (int)lroundf(px[i] + dx), (int)lroundf(py[i] + dy), INK);
    flash(px[i], py[i], hit_time(i));
}

/* text straight from the font bitmap, scaled by sx about cx (-1 mirrored, 1 normal) */
static void text(const char *str, int size, float cx, float top, float sx) {
    const GFXfont *f = &Org_01;
    int width = 0;
    for (const char *c = str; *c; c++) {
        width += f->glyph[*c - f->first].xAdvance * size;
    }

    int cell = (int)ceilf(size * fabsf(sx));
    float x0 = cx - width / 2.0f;
    float baseline = top + (f->yAdvance - 2) * size;

    for (const char *c = str; *c; c++) {
        const GFXglyph *g = &f->glyph[*c - f->first];
        const uint8_t *bits = &f->bitmap[g->bitmapOffset];

        for (int b = 0; b < g->width * g->height; b++) {
            if (bits[b >> 3] & (0x80 >> (b & 7))) {
                float x = cx + (x0 + (g->xOffset + b % g->width) * size - cx) * sx - (sx < 0 ? cell : 0);
                float y = baseline + (g->yOffset + b / g->width) * size;
                for (int yy = 0; yy < size; yy++) {
                    for (int xx = 0; xx < (cell ? cell : 1); xx++) {
                        plot(x + xx, y + yy);
                    }
                }
            }
        }
        x0 += g->xAdvance * size;
    }
}

/* a white 45 degree band sweeping across the logo */
static void glint(void) {
    float u = prog(T_GLINT, T_GLINT_END);
    if (u <= 0 || u >= 1) {
        return;
    }

    float pos = px[1] - 4 + (px[4] - px[1] + 40) * smooth(u);
    for (int y = (int)py[2] - 3; y < floor_y; y++) {
        for (int x = (int)px[1] - 3; x <= px[4] + 3; x++) {
            if (fabsf(x + y - py[2] - pos) < 1) {
                lcd_set_pixel(x, y, 0);
            }
        }
    }
}

void boot_anim_draw(uint32_t t_ms, bool show_text) {
    now = t_ms > BOOT_ANIM_DURATION_MS ? BOOT_ANIM_DURATION_MS : (float)t_ms;

    /* a 44 x 30 M standing on the floor, moved down to stay centered when there is no text */
    float top = show_text ? 28 : 40, bottom = top + 30;
    const float xs[N_PTS] = {-3, 42, 42, 64, 86, 86};
    const float ys[N_PTS] = {bottom, bottom, top, top + 18, top, bottom};
    for (int i = 0; i < N_PTS; i++) {
        px[i] = xs[i];
        py[i] = ys[i];
        len_to[i] = i ? len_to[i - 1] + hypotf(px[i] - px[i - 1], py[i] - py[i - 1]) : 0;
    }
    floor_y = bottom + 2;

    float total = len_to[N_PTS - 1];
    float bold = smooth(prog(T_LAND, T_BOLD));
    float refl = prog(T_LAND + 150, T_REFL);

    lcd_clear(0);
    alpha = 1;
    reflect = false;

    if (now < T_LAND) {
        /* the travelling beam with a bright head */
        float head = total * prog(T_BEAM, T_LAND);
        stroke(0, head, 0);
        for (int i = 0; i < N_PTS - 1 && head > 0; i++) {
            if (head <= len_to[i + 1]) {
                float u = (head - len_to[i]) / (len_to[i + 1] - len_to[i]);
                lcd_fill_circle((int)lroundf(px[i] + (px[i + 1] - px[i]) * u),
                                (int)lroundf(py[i] + (py[i + 1] - py[i]) * u), 2, INK);
                break;
            }
        }
    } else {
        /* the entry leg fades while the rest thickens into the logo */
        alpha = 1 - bold;
        stroke(0, len_to[1], 0);
        alpha = 1;
        stroke(len_to[1], total, 2 * bold);

        /* the floor spreads out from where the beam landed */
        float w = 1 - powf(1 - prog(T_LAND, T_LAND + 550), 3);
        lcd_draw_fast_line((int)(px[5] - (px[5] - 20) * w), (int)floor_y,
                           (int)(px[5] + (108 - px[5]) * w), (int)floor_y, INK);
        flash(px[5], floor_y, T_LAND);
    }

    for (int i = 1; i <= 4; i++) {
        mirror(i);
    }

    if (refl > 0) {
        /* reflection of the logo, fading in on a ripple that calms down */
        reflect = true;
        alpha = 0.7f * smooth(fminf(refl * 2, 1));
        ripple = 3 * (1 - refl) * (1 - refl);
        stroke(len_to[1], total, 2 * bold);
        reflect = false;
    }

    if (show_text && now >= T_TEXT) {
        /* back to front first, as seen in a mirror, then it turns round */
        alpha = smooth(prog(T_TEXT, T_FLIP));
        text("mirror", 3, 64, bottom + 34, -cosf(3.14159265f * smooth(prog(T_FLIP, T_FLIP_END))));
    }

    glint();
}

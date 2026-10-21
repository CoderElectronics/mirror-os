#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "app_elevation.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "sensing/sensing_hal.h"
#include "apps/app_registry.h"
#include "global_events.h"

LOG_MODULE_REGISTER(app_elevation, LOG_LEVEL_INF);

/* the live numbers are re-read this often, a point is added to the graph less often */
#define REFRESH_MS         2000
#define RECORD_INTERVAL_MS 15000

/* one pixel column per recorded point (120 px graph, 3 px padding each side), so the graph covers
 * about 29 minutes before it scrolls */
#define HISTORY_LEN 114

/* the vertical axis never zooms in tighter than this, so sensor noise does not look like a climb */
#define MIN_SPAN_M 6.0f

typedef struct {
    mixel_node_t bar_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} section_header_t;

typedef struct {
    mixel_node_t node;
    layouts_label_data_t data;
} text_line_t;

static struct {
    float altitude_m[HISTORY_LEN];
    int count;
} history;

static char altitude_text[12];
static char range_text[24];
static char pressure_text[20];
static char temperature_text[20];

/* "12.3" or "-4.0", avoids needing float support in snprintf */
static void format_tenths(char *buf, size_t len, float value) {
    int tenths = (int)lroundf(value * 10.0f);

    snprintf(buf, len, "%s%d.%d", tenths < 0 ? "-" : "", abs(tenths) / 10, abs(tenths) % 10);
}

static void history_add(float altitude_m) {
    if (history.count == HISTORY_LEN) {
        memmove(&history.altitude_m[0], &history.altitude_m[1],
                (HISTORY_LEN - 1) * sizeof(history.altitude_m[0]));
        history.count--;
    }
    history.altitude_m[history.count++] = altitude_m;
}

static void history_bounds(float *lo, float *hi) {
    *lo = history.altitude_m[0];
    *hi = history.altitude_m[0];

    for (int i = 1; i < history.count; i++) {
        *lo = MIN(*lo, history.altitude_m[i]);
        *hi = MAX(*hi, history.altitude_m[i]);
    }
}

static void format_texts(const struct sensing_baro_sample *sample) {
    char a[12], b[12];

    format_tenths(altitude_text, sizeof(altitude_text), sample->altitude_m);

    float lo, hi;
    history_bounds(&lo, &hi);
    format_tenths(a, sizeof(a), lo);
    format_tenths(b, sizeof(b), hi);
    snprintf(range_text, sizeof(range_text), "LO %s HI %s", a, b);

    format_tenths(a, sizeof(a), sample->pressure_pa / 100.0f);
    snprintf(pressure_text, sizeof(pressure_text), "%s HPA", a);

    format_tenths(a, sizeof(a), sample->temperature_c);
    snprintf(temperature_text, sizeof(temperature_text), "%s C", a);
}

/* outline, a shaded area under the line and a dot on the newest point */
static void render_graph(mixel_node_t *node, int abs_x, int abs_y) {
    lcd_draw_round_rect(abs_x, abs_y, node->width, node->height, 3, 1);

    if (history.count < 2) {
        return;
    }

    float lo, hi;
    history_bounds(&lo, &hi);

    float span = hi - lo;
    if (span < MIN_SPAN_M) {
        float mid = (hi + lo) / 2.0f;
        lo = mid - MIN_SPAN_M / 2.0f;
        span = MIN_SPAN_M;
    }

    int plot_h = node->height - 6;
    int bottom = abs_y + node->height - 3;
    int prev_x = 0, prev_y = 0;

    for (int i = 0; i < history.count; i++) {
        int x = abs_x + 3 + i;
        int y = bottom - (int)lroundf((history.altitude_m[i] - lo) / span * plot_h);

        if (i % 2 == 0) {
            lcd_draw_fast_line(x, y, x, bottom, 1);
        }
        if (i > 0) {
            lcd_draw_fast_line(prev_x, prev_y, x, y, 1);
        }
        prev_x = x;
        prev_y = y;
    }

    lcd_fill_circle(prev_x, prev_y, 2, 1);
    lcd_fill_circle(prev_x, prev_y, 1, 0);
}

static void init_header(section_header_t *header, mixel_node_t *parent, int y, const char *text) {
    header->label_data = (layouts_label_data_t){ text, &Org_01, 0, 1 };

    mixel_node_init(&header->bar_node, 4, y, 120, 14, false, false, layouts_render_menu_row);
    header->bar_node.user_data = (void *)1;

    mixel_node_init(&header->label_node, 6, 5, 108, 8, false, false, layouts_render_label);
    header->label_node.user_data = &header->label_data;

    mixel_node_add_child(&header->bar_node, &header->label_node);
    mixel_node_add_child(parent, &header->bar_node);
}

static void init_text(text_line_t *line, mixel_node_t *parent, int x, int y, int width, int height,
                      const char *text, uint8_t size) {
    line->data = (layouts_label_data_t){ text, &Org_01, 1, size };

    mixel_node_init(&line->node, x, y, width, height, false, false, layouts_render_label);
    line->node.user_data = &line->data;
    mixel_node_add_child(parent, &line->node);
}

int app_elevation(void) {
    mixel_node_t root_node, content, graph_node, top_bar_node;
    layouts_top_bar_data_t top_bar_data = { "Elevation", ICON_TREND_UP };

    section_header_t alt_header, env_header;
    text_line_t alt_value, range_line, pressure_line, temperature_line;

    memset(&history, 0, sizeof(history));
    snprintf(altitude_text, sizeof(altitude_text), "--");
    snprintf(range_text, sizeof(range_text), "WAITING FOR DATA");
    snprintf(pressure_text, sizeof(pressure_text), "--");
    snprintf(temperature_text, sizeof(temperature_text), "--");

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&content, 0, 17, 128, 111, true, false, NULL);
    mixel_node_add_child(&root_node, &content);

    init_header(&alt_header, &content, 4, "ALTITUDE (M)");
    init_text(&alt_value, &content, 8, 21, 108, 15, altitude_text, 3);

    mixel_node_init(&graph_node, 4, 38, 120, 28, false, false, render_graph);
    mixel_node_add_child(&content, &graph_node);
    init_text(&range_line, &content, 8, 69, 108, 6, range_text, 1);

    init_header(&env_header, &content, 82, "CONDITIONS");
    init_text(&pressure_line, &content, 8, 100, 64, 6, pressure_text, 1);
    init_text(&temperature_line, &content, 76, 100, 48, 6, temperature_text, 1);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_ui_update_focus_list(&root_node);

    const struct input_hal_device *input = input_handle();
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    int64_t last_record_ms = 0;
    bool have_record = false;
    bool needs_render = true;

    /* the first reading goes in right away, the loop below only reads on its idle timeout */
    bool sample_due = true;

    while (1) {
        if (sample_due) {
            struct sensing_baro_sample sample;
            int ret = sensing_baro_measure(&sample);

            if (ret == 0) {
                int64_t now = k_uptime_get();

                if (!have_record || now - last_record_ms >= RECORD_INTERVAL_MS) {
                    history_add(sample.altitude_m);
                    last_record_ms = now;
                    have_record = true;
                } else {
                    /* between records the newest graph point follows the live reading */
                    history.altitude_m[history.count - 1] = sample.altitude_m;
                }
                format_texts(&sample);
                needs_render = true;
            } else {
                LOG_WRN("baro measure failed (%d)", ret);
            }
            sample_due = false;
        }

        if (needs_render) {
            lcd_clear(0);
            mixel_render_tree(&root_node, 0, 0);
            lcd_update();
            needs_render = false;
        }

        uint32_t triggered = k_event_wait(&global_events, EVT_BTN_BACK, true,
                                          K_MSEC(REFRESH_MS));

        if (!triggered) {
            sample_due = true;
            continue;
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }
    }

    /* sensing_baro_measure() leaves the sensor in deep standby after every reading, so there is
     * nothing left running to switch off here */
    return 0;
}

APP_REGISTER(elevation, "Elevation", ICON_TREND_UP, app_elevation);

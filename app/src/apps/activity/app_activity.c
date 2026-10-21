#include <stdio.h>
#include <string.h>
#include <time.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "app_activity.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "sensing/motion_tracker.h"
#include "apps/app_registry.h"
#include "global_events.h"

LOG_MODULE_REGISTER(app_activity, LOG_LEVEL_INF);

#define VIEWPORT_HEIGHT 112
#define SCROLL_STEP     20
#define ROW_X           4
#define ROW_WIDTH       120
#define TEXT_X          8
#define TEXT_WIDTH      108
#define HEADER_HEIGHT   14

/* how often the numbers are re-read while the page is idle */
#define REFRESH_MS 2000

/* y positions inside the scroll layer */
#define Y_STEPS_HEADER   4
#define Y_STEPS_COUNT    26
#define Y_STEPS_CAPTION  46
#define Y_SLEEP_HEADER   60
#define Y_SLEEP_DURATION 82
#define Y_SLEEP_RANGE    98
#define Y_SLEEP_DEEP     108
#define Y_SLEEP_STATUS   118
#define Y_TRACK_HEADER   134
#define Y_TOGGLE_STEPS   154
#define Y_TOGGLE_SLEEP   (Y_TOGGLE_STEPS + 30)
#define CONTENT_BOTTOM   (Y_TOGGLE_SLEEP + LAYOUTS_TOGGLE_HEIGHT + 4)

/* everything the page shows, so it only redraws when something changed */
typedef struct {
    uint32_t steps;
    struct sleep_stats sleep;
    bool steps_on;
    bool sleep_on;
} activity_snapshot_t;

typedef struct {
    mixel_node_t bar_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} section_header_t;

typedef struct {
    mixel_node_t node;
    layouts_label_data_t data;
} text_line_t;

/* text the labels point at, rewritten whenever the snapshot changes */
static char steps_text[12];
static char steps_caption[20];
static char sleep_duration_text[16];
static char sleep_range_text[20];
static char sleep_deep_text[20];
static char sleep_status_text[20];

static void take_snapshot(activity_snapshot_t *snap) {
    snap->steps = motion_tracker_get_steps();
    snap->steps_on = motion_tracker_steps_enabled();
    snap->sleep_on = motion_tracker_sleep_enabled();
    motion_tracker_get_sleep_stats(&snap->sleep);
}

static bool snapshot_changed(const activity_snapshot_t *a, const activity_snapshot_t *b) {
    return a->steps != b->steps
        || a->steps_on != b->steps_on
        || a->sleep_on != b->sleep_on
        || a->sleep.sleep_start_utc != b->sleep.sleep_start_utc
        || a->sleep.uncertain_start_utc != b->sleep.uncertain_start_utc
        || a->sleep.sleep_len_m != b->sleep.sleep_len_m
        || a->sleep.deep_len_m != b->sleep.deep_len_m;
}

/* the RTC holds wall clock time, see activity_service.c, so gmtime gives local time of day */
static void format_clock(char *buf, size_t len, kalg_time_t t) {
    time_t tt = (time_t)t;
    struct tm tm;

    gmtime_r(&tt, &tm);
    snprintf(buf, len, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

static void format_texts(const activity_snapshot_t *snap) {
    snprintf(steps_text, sizeof(steps_text), "%u", (unsigned)snap->steps);
    snprintf(steps_caption, sizeof(steps_caption), "%s", snap->steps_on ? "STEPS" : "STEPS (PAUSED)");

    const struct sleep_stats *sleep = &snap->sleep;
    bool has_data = sleep->sleep_start_utc != 0 && sleep->sleep_len_m > 0;
    bool in_progress = has_data && sleep->uncertain_start_utc != 0;

    if (has_data) {
        char start[8], end[8];
        format_clock(start, sizeof(start), sleep->sleep_start_utc);
        format_clock(end, sizeof(end), sleep->sleep_start_utc + (kalg_time_t)sleep->sleep_len_m * 60);

        snprintf(sleep_duration_text, sizeof(sleep_duration_text), "%uH %02uM",
                 sleep->sleep_len_m / 60, sleep->sleep_len_m % 60);
        snprintf(sleep_range_text, sizeof(sleep_range_text), "%s - %s", start, end);
        snprintf(sleep_deep_text, sizeof(sleep_deep_text), "DEEP %uH %02uM",
                 sleep->deep_len_m / 60, sleep->deep_len_m % 60);
    } else {
        snprintf(sleep_duration_text, sizeof(sleep_duration_text), "--");
        snprintf(sleep_range_text, sizeof(sleep_range_text), "NO SLEEP YET");
        sleep_deep_text[0] = '\0';
    }

    const char *status;
    if (!snap->sleep_on) {
        status = "TRACKING OFF";
    } else if (in_progress) {
        status = "IN PROGRESS";
    } else if (has_data) {
        status = "LAST SLEEP";
    } else {
        status = "WAITING FOR DATA";
    }
    snprintf(sleep_status_text, sizeof(sleep_status_text), "%s", status);
}

static void init_header(section_header_t *header, mixel_node_t *parent, int y, const char *text) {
    header->label_data = (layouts_label_data_t){ text, &Org_01, 0, 1 };

    mixel_node_init(&header->bar_node, ROW_X, y, ROW_WIDTH, HEADER_HEIGHT, false, false,
                    layouts_render_menu_row);
    header->bar_node.user_data = (void *)1;

    mixel_node_init(&header->label_node, 6, 5, ROW_WIDTH - 12, 8, false, false,
                    layouts_render_label);
    header->label_node.user_data = &header->label_data;

    mixel_node_add_child(&header->bar_node, &header->label_node);
    mixel_node_add_child(parent, &header->bar_node);
}

static void init_text(text_line_t *line, mixel_node_t *parent, int y, int height, const char *text,
                      uint8_t size) {
    line->data = (layouts_label_data_t){ text, &Org_01, 1, size };

    mixel_node_init(&line->node, TEXT_X, y, TEXT_WIDTH, height, false, false, layouts_render_label);
    line->node.user_data = &line->data;
    mixel_node_add_child(parent, &line->node);
}

static int steps_toggle_changed(bool on, void *ctx) {
    return motion_tracker_set_steps_enabled(on);
}

static int sleep_toggle_changed(bool on, void *ctx) {
    return motion_tracker_set_sleep_enabled(on);
}

/* is the node fully inside the viewport at the current scroll position */
static bool node_visible(const mixel_node_t *scroll_layer, const mixel_node_t *node) {
    int top = scroll_layer->y + node->y;

    return top >= 0 && top + node->height <= VIEWPORT_HEIGHT;
}

int app_activity(void) {
    mixel_node_t root_node, clip_layer, scroll_layer, top_bar_node;
    layouts_top_bar_data_t top_bar_data = { "Activity", ICON_PERSON };

    section_header_t steps_header, sleep_header, tracking_header;
    text_line_t steps_count, steps_caption_line;
    text_line_t sleep_duration, sleep_range, sleep_deep, sleep_status;
    layouts_toggle_t steps_toggle, sleep_toggle;

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&root_node, &clip_layer);

    mixel_node_init(&scroll_layer, 0, 0, 128, CONTENT_BOTTOM, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    init_header(&steps_header, &scroll_layer, Y_STEPS_HEADER, "STEPS");
    init_text(&steps_count, &scroll_layer, Y_STEPS_COUNT, 15, steps_text, 3);
    init_text(&steps_caption_line, &scroll_layer, Y_STEPS_CAPTION, 6, steps_caption, 1);

    init_header(&sleep_header, &scroll_layer, Y_SLEEP_HEADER, "SLEEP");
    init_text(&sleep_duration, &scroll_layer, Y_SLEEP_DURATION, 10, sleep_duration_text, 2);
    init_text(&sleep_range, &scroll_layer, Y_SLEEP_RANGE, 6, sleep_range_text, 1);
    init_text(&sleep_deep, &scroll_layer, Y_SLEEP_DEEP, 6, sleep_deep_text, 1);
    init_text(&sleep_status, &scroll_layer, Y_SLEEP_STATUS, 6, sleep_status_text, 1);

    init_header(&tracking_header, &scroll_layer, Y_TRACK_HEADER, "TRACKING");

    activity_snapshot_t snap;
    take_snapshot(&snap);
    format_texts(&snap);

    layouts_toggle_init(&steps_toggle, &scroll_layer, ROW_X, Y_TOGGLE_STEPS, ROW_WIDTH, &Org_01,
                        "Step tracking", snap.steps_on, steps_toggle_changed, NULL);
    layouts_toggle_init(&sleep_toggle, &scroll_layer, ROW_X, Y_TOGGLE_SLEEP, ROW_WIDTH, &Org_01,
                        "Sleep tracking", snap.sleep_on, sleep_toggle_changed, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_ui_update_focus_list(&root_node);

    const struct input_hal_device *input = input_handle();

    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    mixel_anim_t scroll_anim = {0};
    int min_scroll_y = VIEWPORT_HEIGHT - CONTENT_BOTTOM;
    int target_scroll_y = 0;
    bool needs_render = true;

    while (1) {
        bool animating = scroll_anim.active;
        k_timeout_t wait_time = (animating || needs_render) ? K_NO_WAIT : K_MSEC(REFRESH_MS);

        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                          true,
                                          wait_time);

        if (!triggered && !animating && !needs_render) {
            /* idle timeout: the tracker runs in the background, pick up its latest numbers */
            activity_snapshot_t latest;
            take_snapshot(&latest);
            if (!snapshot_changed(&snap, &latest)) {
                continue;
            }
            snap = latest;
            format_texts(&snap);
            layouts_toggle_set(&steps_toggle, snap.steps_on);
            layouts_toggle_set(&sleep_toggle, snap.sleep_on);
            needs_render = true;
        }

        /* the switches sit at the bottom: once scrolled there UP/DOWN move between them */
        bool at_bottom = target_scroll_y <= min_scroll_y;

        if (triggered & EVT_BTN_UP) {
            haptics_play(&tick_seq);
            if (at_bottom && mixel_ui_get_focused() != &steps_toggle.container_node) {
                mixel_ui_nav_prev();
            } else {
                target_scroll_y = MIN(target_scroll_y + SCROLL_STEP, 0);
                mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
            }
            needs_render = true;
        }

        if (triggered & EVT_BTN_DOWN) {
            haptics_play(&tick_seq);
            if (!at_bottom) {
                target_scroll_y = MAX(target_scroll_y - SCROLL_STEP, min_scroll_y);
                mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
            } else {
                mixel_ui_nav_next();
            }
            needs_render = true;
        }

        if (triggered & EVT_BTN_SELECT) {
            input_wait(&input->select, false, 1000);

            mixel_node_t *focused = mixel_ui_get_focused();
            layouts_toggle_t *toggle = NULL;
            if (focused == &steps_toggle.container_node) {
                toggle = &steps_toggle;
            } else if (focused == &sleep_toggle.container_node) {
                toggle = &sleep_toggle;
            }

            /* only act on a switch that can actually be seen */
            if (toggle && node_visible(&scroll_layer, &toggle->container_node)) {
                int ret = layouts_toggle_flip(toggle);
                if (ret == 0) {
                    haptics_play(&success_seq);
                } else {
                    LOG_ERR("could not change tracking (%d)", ret);
                    haptics_play(&back_seq);
                }

                take_snapshot(&snap);
                format_texts(&snap);
                needs_render = true;
            }
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        mixel_anim_tick(&scroll_anim);

        /* animating was sampled before the tick, so the frame that finishes the scroll draws too */
        if (needs_render || animating) {
            lcd_clear(0);
            mixel_render_tree(&root_node, 0, 0);
            lcd_update();
            needs_render = false;
        }

        k_msleep(15);
    }

    return 0;
}

APP_REGISTER(activity, "Activity", ICON_PERSON, app_activity);

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "app_timers.h"
#include "timers_service.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "apps/app_registry.h"
#include "global_events.h"

LOG_MODULE_REGISTER(app_timers, LOG_LEVEL_INF);

#define BUTTONS (EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK)

#define VIEWPORT_HEIGHT 112
#define SCROLL_PADDING  4

/* holding select on a timer or alarm this long deletes it */
#define DELETE_HOLD_MS 700

/* ---------------------------------------------------------------------------------------------
 * Adding
 * ------------------------------------------------------------------------------------------- */

/* shown under the add rows when adding fails, empty otherwise */
static char status_text[24];

static void set_status_from_error(int err) {
    if (err >= 0) {
        status_text[0] = '\0';
        return;
    }

    snprintf(status_text, sizeof(status_text), "%s",
             err == -ENODATA ? "CLOCK NOT SET" : err == -ENOSPC ? "LIST IS FULL" : "COULD NOT ADD");
}

static void new_timer(void) {
    struct drv2605_rom_data back_seq = haptics_effect_single(88);
    int hour = 0, minute = 5;

    if (!layouts_time_picker("New timer", ICON_HOURGLASS, true, &hour, &minute)) {
        return;
    }

    int ret = timers_service_add_timer(MIN(hour * 60 + minute, TIMERS_MAX_MINUTES));
    if (ret < 0) {
        LOG_ERR("could not add timer (%d)", ret);
        haptics_play(&back_seq);
    }
    set_status_from_error(ret);
}

static void new_alarm(void) {
    struct drv2605_rom_data back_seq = haptics_effect_single(88);
    int hour = 7, minute = 0;

    if (!layouts_time_picker("New alarm", ICON_ALARM, false, &hour, &minute)) {
        return;
    }

    int ret = timers_service_add_alarm(hour, minute);
    if (ret < 0) {
        LOG_ERR("could not add alarm (%d)", ret);
        haptics_play(&back_seq);
    }
    set_status_from_error(ret);
}

/* ---------------------------------------------------------------------------------------------
 * Main page: sections of switches, one per timer or alarm, then rows to add new ones
 * ------------------------------------------------------------------------------------------- */

typedef struct {
    mixel_node_t bar_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} section_header_t;

typedef struct {
    mixel_node_t node;
    layouts_label_data_t data;
} text_line_t;

typedef struct {
    mixel_node_t container_node;
    mixel_node_t icon_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
    unsigned char icon;
} add_row_t;

static struct {
    mixel_node_t root_node, clip_layer, scroll_layer, top_bar_node;
    layouts_top_bar_data_t top_bar_data;
    mixel_scroller_t scroller;

    section_header_t timers_header, alarms_header, add_header;
    text_line_t no_timers, no_alarms, status_line;
    add_row_t add_timer_row, add_alarm_row;

    layouts_toggle_t toggles[TIMERS_MAX];
    int toggle_slot[TIMERS_MAX];
    char toggle_text[TIMERS_MAX][20];
    int toggle_count;

    /* number of focusable rows, switches first and then the two add rows */
    int focus_count;
} ui = { .top_bar_data = { "Timers", ICON_ALARM } };

static void init_header(section_header_t *header, mixel_node_t *parent, int y, const char *text) {
    header->label_data = (layouts_label_data_t){ text, &Org_01, 0, 1 };

    mixel_node_init(&header->bar_node, 4, y, 120, 14, false, false, layouts_render_menu_row);
    header->bar_node.user_data = (void *)1;

    mixel_node_init(&header->label_node, 6, 5, 108, 8, false, false, layouts_render_label);
    header->label_node.user_data = &header->label_data;

    mixel_node_add_child(&header->bar_node, &header->label_node);
    mixel_node_add_child(parent, &header->bar_node);
}

static void init_text(text_line_t *line, mixel_node_t *parent, int y, const char *text) {
    line->data = (layouts_label_data_t){ text, &Org_01, 1, 1 };

    mixel_node_init(&line->node, 8, y, 108, 6, false, false, layouts_render_label);
    line->node.user_data = &line->data;
    mixel_node_add_child(parent, &line->node);
}

static void init_add_row(add_row_t *row, mixel_node_t *parent, int y, const char *text,
                         unsigned char icon) {
    row->icon = icon;
    row->label_data = (layouts_label_data_t){ text, &Org_01, 0, 1 };

    mixel_node_init(&row->container_node, 4, y, 120, LAYOUTS_TOGGLE_HEIGHT, false, true,
                    layouts_render_menu_row);
    row->container_node.user_data = (void *)1;

    mixel_node_init(&row->icon_node, 7, 7, 12, 12, false, false, layouts_render_icon);
    row->icon_node.user_data = &row->icon;

    mixel_node_init(&row->label_node, 25, 11, 90, 16, false, false, layouts_render_label);
    row->label_node.user_data = &row->label_data;

    mixel_node_add_child(&row->container_node, &row->label_node);
    mixel_node_add_child(&row->container_node, &row->icon_node);
    mixel_node_add_child(parent, &row->container_node);
}

/* a timer's switch cancels it, an alarm's switch turns it off and on */
static int entry_toggled(bool on, void *ctx) {
    int slot = (int)(intptr_t)ctx;
    struct timers_info info;

    if (!timers_service_get(slot, &info)) {
        return -ENOENT;
    }

    if (info.kind == TIMERS_KIND_TIMER) {
        return timers_service_remove(slot);
    }
    return timers_service_set_enabled(slot, on);
}

static void format_entry(char *buf, size_t len, const struct timers_info *info) {
    if (info->kind == TIMERS_KIND_ALARM) {
        snprintf(buf, len, "%02u:%02u", info->hour, info->minute);
    } else if (info->minutes_left >= 60) {
        snprintf(buf, len, "%uH %02uM LEFT", (unsigned)(info->minutes_left / 60),
                 (unsigned)(info->minutes_left % 60));
    } else {
        snprintf(buf, len, "%uM LEFT", (unsigned)info->minutes_left);
    }
}

/* adds the switches of one kind of entry at y, returns the y below them */
static int add_entries(enum timers_kind kind, int y, text_line_t *empty_line, const char *empty_text) {
    int added = 0;

    for (int slot = 0; slot < TIMERS_MAX; slot++) {
        struct timers_info info;

        if (!timers_service_get(slot, &info) || info.kind != kind) {
            continue;
        }

        int i = ui.toggle_count++;
        ui.toggle_slot[i] = slot;
        format_entry(ui.toggle_text[i], sizeof(ui.toggle_text[i]), &info);

        layouts_toggle_init(&ui.toggles[i], &ui.scroll_layer, 4, y, 120, &Org_01,
                            ui.toggle_text[i], kind == TIMERS_KIND_TIMER || info.enabled,
                            entry_toggled, (void *)(intptr_t)slot);
        y += 30;
        added++;
    }

    if (!added) {
        init_text(empty_line, &ui.scroll_layer, y, empty_text);
        y += 12;
    }

    return y;
}

/* (re)build the whole page from the service's current entries, cheap enough to do on any change */
static void build_page(int focus_pos) {
    ui.toggle_count = 0;

    mixel_node_init(&ui.root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);
    mixel_node_init(&ui.clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&ui.root_node, &ui.clip_layer);
    mixel_node_init(&ui.scroll_layer, 0, ui.scroll_layer.y, 128, 0, false, false, NULL);
    mixel_node_add_child(&ui.clip_layer, &ui.scroll_layer);

    int y = 4;

    init_header(&ui.timers_header, &ui.scroll_layer, y, "TIMERS");
    y = add_entries(TIMERS_KIND_TIMER, y + 18, &ui.no_timers, "NO TIMERS");

    init_header(&ui.alarms_header, &ui.scroll_layer, y + 4, "ALARMS");
    y = add_entries(TIMERS_KIND_ALARM, y + 22, &ui.no_alarms, "NO ALARMS");

    /* only takes up room while there is something to say */
    if (status_text[0]) {
        init_text(&ui.status_line, &ui.scroll_layer, y + 4, status_text);
        y += 12;
    }

    init_header(&ui.add_header, &ui.scroll_layer, y + 4, "ADD");
    init_add_row(&ui.add_timer_row, &ui.scroll_layer, y + 22, "New timer", ICON_HOURGLASS);
    init_add_row(&ui.add_alarm_row, &ui.scroll_layer, y + 52, "New alarm", ICON_ALARM);

    ui.scroll_layer.height = y + 52 + LAYOUTS_TOGGLE_HEIGHT + 4;
    mixel_scroller_sync(&ui.scroller);

    mixel_node_init(&ui.top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    ui.top_bar_node.user_data = &ui.top_bar_data;
    mixel_node_add_child(&ui.root_node, &ui.top_bar_node);

    mixel_ui_update_focus_list(&ui.root_node);

    ui.focus_count = ui.toggle_count + 2;
    for (int i = 0; i < focus_pos && i < ui.focus_count - 1; i++) {
        mixel_ui_nav_next();
    }
}


int app_timers(void) {
    const struct input_hal_device *input = input_handle();

    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    /* anything that was buzzing has been seen now */
    timers_service_dismiss();

    int focus_pos = 0;
    bool needs_render = true;

    /* the page keeps its scroll position across rebuilds, but starts at the top when opened */
    ui.scroll_layer.y = 0;
    mixel_scroller_init(&ui.scroller, &ui.scroll_layer, VIEWPORT_HEIGHT);
    build_page(focus_pos);

    while (1) {
        bool animating = mixel_scroller_active(&ui.scroller);
        k_timeout_t wait_time = (animating || needs_render) ? K_NO_WAIT : K_FOREVER;

        /* sleeps until a button press or the minute tick that refreshes the countdowns */
        uint32_t triggered = k_event_wait(&global_events, BUTTONS | EVT_RTC_MINUTE, true, wait_time);

        bool rebuild = false;

        if (triggered & EVT_RTC_MINUTE) {
            rebuild = true;
        }

        if (triggered & EVT_BTN_UP) {
            haptics_play(&tick_seq);
            if (focus_pos > 0) {
                focus_pos--;
                mixel_ui_nav_prev();
            } else {
                /* on the first row, one more click scrolls up to the top of the page */
                mixel_scroller_scroll_to(&ui.scroller, 0);
            }
        }

        if (triggered & EVT_BTN_DOWN) {
            haptics_play(&tick_seq);
            if (focus_pos < ui.focus_count - 1) {
                focus_pos++;
                mixel_ui_nav_next();
            } else {
                mixel_scroller_scroll_to(&ui.scroller, mixel_scroller_min_y(&ui.scroller));
            }
        }

        if (triggered & EVT_BTN_SELECT) {
            mixel_node_t *focused = mixel_ui_get_focused();

            int toggle_index = -1;
            for (int i = 0; i < ui.toggle_count; i++) {
                if (focused == &ui.toggles[i].container_node) {
                    toggle_index = i;
                    break;
                }
            }

            /*
             * On an entry a short press flips its switch and a long press deletes it, so what the
             * press means is only known once it is released or has been held long enough. The add
             * rows act at once.
             */
            bool deleted = false;
            if (toggle_index >= 0) {
                int64_t start = k_uptime_get();

                while (input_get(&input->select)) {
                    if (k_uptime_get() - start >= DELETE_HOLD_MS) {
                        deleted = true;
                        break;
                    }
                    k_msleep(10);
                }
            }
            input_wait(&input->select, false, 1000);

            if (deleted) {
                int ret = timers_service_remove(ui.toggle_slot[toggle_index]);
                if (ret == 0) {
                    haptics_play(&success_seq);
                } else {
                    LOG_ERR("could not delete entry (%d)", ret);
                    haptics_play(&back_seq);
                }
                status_text[0] = '\0';
                rebuild = true;
            } else if (focused == &ui.add_timer_row.container_node) {
                haptics_play(&success_seq);
                new_timer();
                rebuild = true;
            } else if (focused == &ui.add_alarm_row.container_node) {
                haptics_play(&success_seq);
                new_alarm();
                rebuild = true;
            } else if (toggle_index >= 0) {
                int ret = layouts_toggle_flip(&ui.toggles[toggle_index]);
                if (ret == 0) {
                    haptics_play(&success_seq);
                } else {
                    LOG_ERR("could not change entry (%d)", ret);
                    haptics_play(&back_seq);
                }
                /* a cancelled timer disappears, so the list has to be rebuilt */
                rebuild = true;
            }
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        if (rebuild) {
            build_page(focus_pos);
            focus_pos = MIN(focus_pos, ui.focus_count - 1);
            needs_render = true;
        }

        if (triggered || rebuild) {
            mixel_scroller_follow_focus(&ui.scroller, SCROLL_PADDING);
        }

        mixel_scroller_tick(&ui.scroller);

        /* animating was sampled before the tick, so the frame that finishes the scroll draws too */
        if (needs_render || animating || triggered) {
            lcd_clear(0);
            mixel_render_tree(&ui.root_node, 0, 0);
            lcd_update();
            needs_render = false;
        }

        k_msleep(15);
    }

    return 0;
}

APP_REGISTER(timers, "Timers", ICON_ALARM, app_timers);

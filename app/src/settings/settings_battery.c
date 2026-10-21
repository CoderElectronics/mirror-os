#include <errno.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "settings_battery.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "pmic/pmic_hal.h"
#include "global_events.h"

LOG_MODULE_REGISTER(settings_battery, LOG_LEVEL_INF);

#define VIEWPORT_HEIGHT 112
#define SCROLL_STEP     20

/* how often the numbers are re-read while the page is open */
#define REFRESH_MS 5000

/* how long SELECT has to be held on the warning screen */
#define SHIP_HOLD_MS 3000

/* below this rate (milli-percent per hour) the gauge's estimate is too noisy to give a time from */
#define MIN_RATE_MPCT_PER_HR 500

/* longest time worth showing, anything above reads as no estimate */
#define MAX_ESTIMATE_MIN (100 * 60)

/* ---------------------------------------------------------------------------------------------
 * Ship mode warning screen
 * ------------------------------------------------------------------------------------------- */

static void ship_mode_warning(void) {
    static const char *const body[] = {
        "Ship mode turns the",
        "watch off. Connect",
        "USB to power it",
        "back on.",
    };
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    /* the second footer line is replaced by the error if ship mode does not start */
    layouts_notice_t notice = {
        .title = "WARNING",
        .body = body,
        .body_count = ARRAY_SIZE(body),
        .footer = { "Hold SELECT to start", "BACK to cancel" },
    };

    while (layouts_notice_confirm("Ship mode", ICON_BATTERY_WARNING, &notice, SHIP_HOLD_MS)) {
        /* does not return when it works, the watch is off */
        int ret = pmic_enter_ship_mode();

        LOG_ERR("ship mode did not start (%d)", ret);
        notice.footer[1] = ret == -EBUSY ? "UNPLUG USB FIRST" : "SHIP MODE FAILED";
        haptics_play(&back_seq);
    }
}

/* ---------------------------------------------------------------------------------------------
 * Battery page
 * ------------------------------------------------------------------------------------------- */

/* everything the page shows, so it only redraws when something changed */
typedef struct {
    bool have_reading; /* false without a battery or fuel gauge */
    uint8_t percent;
    uint32_t voltage_mv;
    int32_t rate_mpct_per_hr;
    bool charging;
    bool charger_error;
    bool vbus;
} battery_snapshot_t;

static char percent_text[8];
static char state_text[20];
static char voltage_text[16];
static char time_text[24];

static void take_snapshot(battery_snapshot_t *snap) {
    struct pmic_battery_status battery = {0};
    struct pmic_charge_status charge = {0};

    *snap = (battery_snapshot_t){0};

    if (pmic_get_battery_status(&battery) == 0 && battery.voltage_mv != 0) {
        snap->have_reading = true;
        snap->percent = battery.percent;
        snap->voltage_mv = battery.voltage_mv;
        snap->rate_mpct_per_hr = battery.rate_mpct_per_hr;
    }

    if (pmic_get_charge_status(&charge) == 0) {
        snap->charging = charge.charging;
        snap->charger_error = charge.error;
        snap->vbus = charge.vbus_present;
    }
}

static bool snapshot_changed(const battery_snapshot_t *a, const battery_snapshot_t *b) {
    return a->have_reading != b->have_reading
        || a->percent != b->percent
        || a->voltage_mv != b->voltage_mv
        || a->rate_mpct_per_hr != b->rate_mpct_per_hr
        || a->charging != b->charging
        || a->charger_error != b->charger_error
        || a->vbus != b->vbus;
}

/* minutes it takes to change `percent_left` percent at the gauge's current rate, -1 if unknown */
static int estimate_minutes(int percent_left, int32_t rate_mpct_per_hr) {
    int32_t rate = rate_mpct_per_hr < 0 ? -rate_mpct_per_hr : rate_mpct_per_hr;

    if (rate < MIN_RATE_MPCT_PER_HR) {
        return -1;
    }

    int64_t minutes = (int64_t)percent_left * 1000 * 60 / rate;
    return minutes >= MAX_ESTIMATE_MIN ? -1 : (int)minutes;
}

/* "2H 05M LEFT", or "1D 03H LEFT" once it is 24 hours or more */
static void format_duration(char *buf, size_t len, int minutes, const char *suffix) {
    if (minutes >= 24 * 60) {
        snprintf(buf, len, "%uD %02uH %s", (unsigned)(minutes / (24 * 60)),
                 (unsigned)((minutes / 60) % 24), suffix);
    } else {
        snprintf(buf, len, "%uH %02uM %s", (unsigned)(minutes / 60), (unsigned)(minutes % 60), suffix);
    }
}

static void format_texts(const battery_snapshot_t *snap) {
    if (!snap->have_reading) {
        snprintf(percent_text, sizeof(percent_text), "--");
        snprintf(voltage_text, sizeof(voltage_text), "-- V");
        snprintf(time_text, sizeof(time_text), "NO BATTERY DATA");
    } else {
        snprintf(percent_text, sizeof(percent_text), "%u%%", snap->percent);
        snprintf(voltage_text, sizeof(voltage_text), "%u.%02u V",
                 (unsigned)(snap->voltage_mv / 1000), (unsigned)((snap->voltage_mv % 1000) / 10));

        if (snap->charger_error) {
            snprintf(time_text, sizeof(time_text), "--");
        } else if (snap->charging) {
            int minutes = snap->percent >= 100 ? 0
                        : estimate_minutes(100 - snap->percent, snap->rate_mpct_per_hr);

            if (snap->percent >= 100) {
                snprintf(time_text, sizeof(time_text), "FULL");
            } else if (minutes < 0 || snap->rate_mpct_per_hr <= 0) {
                snprintf(time_text, sizeof(time_text), "CALCULATING");
            } else {
                format_duration(time_text, sizeof(time_text), minutes, "TO FULL");
            }
        } else if (snap->vbus) {
            /* on USB but not charging: the charger has finished */
            snprintf(time_text, sizeof(time_text), "FULL");
        } else {
            int minutes = snap->rate_mpct_per_hr < 0
                        ? estimate_minutes(snap->percent, snap->rate_mpct_per_hr) : -1;

            if (minutes < 0) {
                snprintf(time_text, sizeof(time_text), "CALCULATING");
            } else {
                format_duration(time_text, sizeof(time_text), minutes, "LEFT");
            }
        }
    }

    const char *state = snap->charger_error ? "CHARGER ERROR"
                      : snap->charging      ? "CHARGING"
                      : snap->vbus          ? "CHARGED"
                                            : "ON BATTERY";
    snprintf(state_text, sizeof(state_text), "%s", state);
}

/* is the node fully inside the viewport at the current scroll position */
static bool node_visible(const mixel_node_t *scroll_layer, const mixel_node_t *node) {
    int top = scroll_layer->y + node->y;

    return top >= 0 && top + node->height <= VIEWPORT_HEIGHT;
}

int settings_battery(void) {
    mixel_node_t root_node, clip_layer, scroll_layer, top_bar_node;
    layouts_top_bar_data_t top_bar_data = { "Battery", ICON_BATTERY_3 };

    layouts_section_header_t battery_header, details_header;
    layouts_text_line_t percent_line, state_line, voltage_line, time_line;
    layouts_menu_item_t ship_button = {
        .text = "Ship mode", .icon = ICON_BATTERY_WARNING,
    };

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&root_node, &clip_layer);

    mixel_node_init(&scroll_layer, 0, 0, 128, 128, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    battery_snapshot_t snap;
    take_snapshot(&snap);
    format_texts(&snap);

    layouts_section_header_init(&battery_header, &scroll_layer, 4, "BATTERY");
    layouts_text_line_init(&percent_line, &scroll_layer, 21, 15, percent_text, 3);
    layouts_text_line_init(&state_line, &scroll_layer, 40, 6, state_text, 1);

    layouts_section_header_init(&details_header, &scroll_layer, 54, "DETAILS");
    layouts_text_line_init(&voltage_line, &scroll_layer, 72, 6, voltage_text, 1);
    layouts_text_line_init(&time_line, &scroll_layer, 82, 6, time_text, 1);

    /* the ship mode button, built like a menu row */
    ship_button.label_data = (layouts_label_data_t){ ship_button.text, &Org_01, 0, 1 };
    mixel_node_init(&ship_button.container_node, 4, 98, 120, 26, false, true, layouts_render_menu_row);
    ship_button.container_node.user_data = (void *)1;
    mixel_node_init(&ship_button.icon_node, 7, 7, 12, 12, false, false, layouts_render_icon);
    ship_button.icon_node.user_data = &ship_button.icon;
    mixel_node_init(&ship_button.label_node, 25, 11, 90, 16, false, false, layouts_render_label);
    ship_button.label_node.user_data = &ship_button.label_data;
    mixel_node_add_child(&ship_button.container_node, &ship_button.label_node);
    mixel_node_add_child(&ship_button.container_node, &ship_button.icon_node);
    mixel_node_add_child(&scroll_layer, &ship_button.container_node);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_ui_update_focus_list(&root_node);

    mixel_scroller_t scroller;
    mixel_scroller_init(&scroller, &scroll_layer, VIEWPORT_HEIGHT);

    const struct input_hal_device *input = input_handle();
    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    bool needs_render = true;

    while (1) {
        bool animating = mixel_scroller_active(&scroller);
        k_timeout_t wait_time = (animating || needs_render) ? K_NO_WAIT : K_MSEC(REFRESH_MS);

        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                          true, wait_time);

        if (!triggered && !animating && !needs_render) {
            /* idle timeout: pick up the latest readings */
            battery_snapshot_t latest;
            take_snapshot(&latest);
            if (!snapshot_changed(&snap, &latest)) {
                continue;
            }
            snap = latest;
            format_texts(&snap);
            needs_render = true;
        }

        if (triggered & EVT_BTN_UP) {
            haptics_play(&tick_seq);
            mixel_scroller_scroll_by(&scroller, SCROLL_STEP);
            needs_render = true;
        }

        if (triggered & EVT_BTN_DOWN) {
            haptics_play(&tick_seq);
            mixel_scroller_scroll_by(&scroller, -SCROLL_STEP);
            needs_render = true;
        }

        if (triggered & EVT_BTN_SELECT) {
            input_wait(&input->select, false, 1000);

            /* only act on the button when it can actually be seen */
            if (node_visible(&scroll_layer, &ship_button.container_node)) {
                haptics_play(&success_seq);
                ship_mode_warning();

                /* the warning screen has its own focus list, restore ours */
                mixel_ui_update_focus_list(&root_node);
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

        mixel_scroller_tick(&scroller);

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

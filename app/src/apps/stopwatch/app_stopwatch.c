#include <zephyr/kernel.h>
#include <stdio.h>

#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "apps/app_registry.h"

typedef struct {
    int64_t elapsed;
    bool running;
    int64_t start_time;
} stopwatch_state_t;

static void render_stopwatch_time(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    stopwatch_state_t *state = (stopwatch_state_t *)node->user_data;
    int64_t current_elapsed = state->elapsed;

    if (state->running) {
        current_elapsed += k_uptime_get() - state->start_time;
    }

    char time_str[32];
    char time_str_ms[32];

    int ms = current_elapsed % 1000;
    int sec = (current_elapsed / 1000) % 60;
    int min = (current_elapsed / 60000);

    snprintf(time_str, sizeof(time_str), "%02d:%02d", min, sec);
    snprintf(time_str_ms, sizeof(time_str), ".%03d", ms);

    lcd_draw_font_lc(abs_x, abs_y, time_str, &Org_01, 1, 4);
    lcd_draw_font_lc(abs_x, abs_y + 28, time_str_ms, &Org_01, 1, 2);
}

/**
 * Custom mixel render function for dynamic side button indicators.
 */
static void render_side_buttons(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;
    stopwatch_state_t *state = (stopwatch_state_t *)node->user_data;

    if (!state->running) {
        lcd_draw_char_lc(abs_x, abs_y + 24, ICON_NEXT, &Mirror_Icons12, 1, 1);
    } else if (state->running) {
        lcd_draw_char_lc(abs_x, abs_y + 24, ICON_PAUSE, &Mirror_Icons12, 1, 1);
    }

    if (state->elapsed > 0 || state->running) {
        lcd_draw_char_lc(abs_x, abs_y + 108, ICON_ARROW_ROTATE_ANTI_CLOCK, &Mirror_Icons12, 1, 1);
    }
}

int app_stopwatch(void) {
    mixel_node_t root_node, top_bar_node, time_node, side_buttons_node;
    stopwatch_state_t state = { .elapsed = 0, .running = false, .start_time = 0 };
    layouts_top_bar_data_t top_bar_data = { "Stopwatch", ICON_CLOCK };

    mixel_node_init(&root_node, 0, 0, 128, 128, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_node_init(&time_node, 16, 60, 100, 30, false, false, render_stopwatch_time);
    time_node.user_data = &state;
    mixel_node_add_child(&root_node, &time_node);

    mixel_node_init(&side_buttons_node, 110, 0, 14, 128, false, false, render_side_buttons);
    side_buttons_node.user_data = &state;
    mixel_node_add_child(&root_node, &side_buttons_node);

    const struct input_hal_device *input = input_handle();

    bool curr_up_state, curr_down_state, curr_select_state, curr_back_state;
    bool last_up_state = false, last_down_state = false, last_select_state = false, last_back_state = false;

    struct drv2605_rom_data pause_seq = haptics_effect_single(9);
    struct drv2605_rom_data restart_seq = haptics_effect_single(9);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    while (1) {
        curr_up_state = input_get(&input->up);
        curr_down_state = input_get(&input->down);
        curr_select_state = input_get(&input->select);
        curr_back_state = input_get(&input->back);

        if (curr_up_state && !last_up_state) {
            haptics_play(&pause_seq);
            if (!state.running) {
                state.running = true;
                state.start_time = k_uptime_get();
            } else {
                state.running = false;
                state.elapsed += k_uptime_get() - state.start_time;
            }
        }

        if (curr_down_state && !last_down_state) {
            haptics_play(&restart_seq);
            state.running = false;
            state.elapsed = 0;
        }

        if (curr_back_state && !last_back_state) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        last_up_state = curr_up_state;
        last_down_state = curr_down_state;
        last_select_state = curr_select_state;
        last_back_state = curr_back_state;

        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();

        k_msleep(15);
    }

    return 0;
}

APP_REGISTER(stopwatch, "Stopwatch", ICON_CLOCK, app_stopwatch);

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
#include "global_config.h"
#include "global_events.h"

#define VIEWPORT_HEIGHT 112
#define MAX_CHARS_PER_LINE 18
#define LINE_HEIGHT 12

const char ABOUT_TEXT[] =
    "Mirror OS\n"
    "Version " MIRROR_VERSION " (" __DATE__ ")\n"
    "by " MIRROR_AUTHOR ".\n"
    "\n"
    "Designed in California.\n\n"
    "Falls under the MIT License.\n\n"
    "Open-source components:\n"
    "- Zephyr\n"
    "- UVM32\n"
    "- Tiny Pixel Icons\n"
    "- ORG01 Font";

typedef struct {
    const char *text;
    int total_height;
} about_text_data_t;

/**
 * Custom mixel render function for wrapping multi-line text,
 * drawing the first line at a larger font size, and calculating total height.
 */
static void render_about_text(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    about_text_data_t *data = (about_text_data_t *)node->user_data;
    const char *text = data->text;

    int current_y = abs_y;
    const char *ptr = text;
    char line_buffer[32];
    bool is_first_line = true;

    int base_line_height = Org_01.yAdvance;
    int base_char_width = 6;

    while (*ptr != '\0') {
        while (*ptr == ' ') ptr++;
        if (*ptr == '\0') break;

        int scale = is_first_line ? 2 : 1;
        int max_chars = node->width / (base_char_width * scale) + 3;
        int step_y = base_line_height * scale;
        int char_count = 0;
        const char *line_end = ptr;
        const char *last_space = NULL;

        while (*line_end != '\0' && *line_end != '\n' && char_count < max_chars) {
            if (*line_end == ' ') {
                last_space = line_end;
            }
            line_end++;
            char_count++;
        }

        if (*line_end != '\0' && *line_end != '\n' && last_space != NULL && char_count == max_chars) {
            line_end = last_space;
        }

        int len = line_end - ptr;
        if (len >= sizeof(line_buffer)) {
            len = sizeof(line_buffer) - 1;
        }

        strncpy(line_buffer, ptr, len);
        line_buffer[len] = '\0';

        lcd_draw_font_lc(abs_x, current_y, line_buffer, &Org_01, 1, scale);
        current_y += step_y;

        ptr = line_end;
        if (*ptr == '\n' || *ptr == ' ') {
            ptr++;
        }

        is_first_line = false;
    }

    data->total_height = current_y - abs_y;
}

int settings_about(void) {
    mixel_node_t root_node, clip_layer, scroll_layer, top_bar_node, text_node;
    layouts_top_bar_data_t top_bar_data = { "About", ICON_STAR };
    about_text_data_t text_data = { .text = ABOUT_TEXT, .total_height = 0 };

    mixel_node_init(&root_node, 0, 0, 128, 128, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_node_init(&clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&root_node, &clip_layer);

    mixel_node_init(&scroll_layer, 0, 1, 128, VIEWPORT_HEIGHT, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    // Pass the struct instead of just the string
    mixel_node_init(&text_node, 10, 10, 108, 88, false, false, render_about_text);
    text_node.user_data = &text_data;
    mixel_node_add_child(&scroll_layer, &text_node);

    const struct input_hal_device *input = input_handle();

    bool render_frame = false;
    mixel_anim_t scroll_anim = {0};
    int target_scroll_y = scroll_layer.y;

    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    while (1) {
        int max_scroll_y = 0;
        int min_scroll_y = 0;

        if (text_data.total_height > 0) {
            int content_bottom = text_node.y + text_data.total_height + 10;

            if (content_bottom > VIEWPORT_HEIGHT) {
                min_scroll_y = VIEWPORT_HEIGHT - content_bottom;
            }
        }

        k_timeout_t wait_time = scroll_anim.active || !render_frame ? K_NO_WAIT : K_FOREVER;

        uint32_t triggered = k_event_wait(&global_events,
                                                EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_BACK,
                                                true,
                                                wait_time);

        if (triggered & EVT_BTN_UP) {
            haptics_play(&tick_seq);
            target_scroll_y += 20;
            if (target_scroll_y > max_scroll_y) target_scroll_y = max_scroll_y;

            mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
        }

        if (triggered & EVT_BTN_DOWN) {
            haptics_play(&tick_seq);
            target_scroll_y -= 20;
            if (target_scroll_y < min_scroll_y) target_scroll_y = min_scroll_y;

            mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        mixel_anim_tick(&scroll_anim);

        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();
        render_frame = true;

        k_msleep(15);
    }

    return 0;
}

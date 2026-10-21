#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include "lcd/mixel.h"
#include "input/input_hal.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "haptics/haptics_hal.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "global_events.h"

/**
 * OS wide common rendering widgets
 */
void layouts_render_top_bar(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    layouts_top_bar_data_t *top_bar = (layouts_top_bar_data_t *)node->user_data;

    lcd_fill_rect(abs_x, abs_y, node->width, node->height, 1);
    lcd_draw_font_lc(abs_x + 5, abs_y + 5, top_bar->label, &Org_01, 0, 1);

    lcd_draw_char_lc(abs_x + node->width - Mirror_Icons12.yAdvance - ((node->height / 2) - (Mirror_Icons12.yAdvance / 2)),
        abs_y + (node->height / 2) - (Mirror_Icons12.yAdvance / 2),
        top_bar->icon, &Mirror_Icons12, 0, 1);
}

/**
 * generic reusable rendering widgets for different layouts.
 */
void layouts_render_icon(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    unsigned char label = *(unsigned char *)node->user_data;
    lcd_draw_char_lc(abs_x, abs_y, label, &Mirror_Icons12, 0, 1);
}

void layouts_render_bitmap(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    uint8_t *custom_icon = *(uint8_t **)node->user_data;
    lcd_draw_bitmap(abs_x, abs_y, custom_icon, 12, 12, 0);
}

void layouts_render_label(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    layouts_label_data_t *label = (layouts_label_data_t *)node->user_data;
    lcd_draw_font_lc(abs_x, abs_y, label->text, label->font, label->color, label->size);
}

void layouts_render_fill_rect(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;
    lcd_fill_rect(abs_x, abs_y, node->width, node->height, color);
}

void layouts_render_fill_rect_round(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;
    lcd_fill_round_rect(abs_x, abs_y, node->width, node->height, node->height / 3, color);
}

void layouts_render_rect(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;
    lcd_draw_rect(abs_x, abs_y, node->width, node->height, color);
}

void layouts_render_menu_row(mixel_node_t *node, int abs_x, int abs_y) {
    int color = (int)(intptr_t)node->user_data;

    lcd_fill_round_rect(abs_x, abs_y, node->width, node->height, node->height / 3, color);

    if (node->is_focused) {
        lcd_draw_round_rect(abs_x+2, abs_y+2, node->width-4, node->height-4, (node->height-4) / 3, 0);
    }
}

/**
 * Draws the switch of a layouts_toggle_t: a pill with a knob. On = filled pill with the knob on
 * the right, off = outlined pill with the knob on the left. Drawn in the inverse of the row
 * (row is filled), like the row's label.
 */
#define TOGGLE_SWITCH_W 22
#define TOGGLE_SWITCH_H 12

void layouts_render_toggle_switch(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    const layouts_toggle_t *toggle = (const layouts_toggle_t *)node->user_data;
    int r = node->height / 2;
    int cy = abs_y + r;

    if (toggle->on) {
        lcd_fill_round_rect(abs_x, abs_y, node->width, node->height, r, 0);
        lcd_fill_circle(abs_x + node->width - r - 1, cy, r - 2, 1);
    } else {
        lcd_draw_round_rect(abs_x, abs_y, node->width, node->height, r, 0);
        lcd_fill_circle(abs_x + r, cy, r - 3, 0);
    }
}

void layouts_toggle_init(layouts_toggle_t *toggle, mixel_node_t *parent, int x, int y, int width,
                         const GFXfont *font, const char *text, bool on,
                         int (*on_change)(bool on, void *ctx), void *ctx) {
    toggle->text = text;
    toggle->on = on;
    toggle->on_change = on_change;
    toggle->ctx = ctx;

    toggle->label_data.text = text;
    toggle->label_data.font = font;
    toggle->label_data.color = 0;
    toggle->label_data.size = 1;

    mixel_node_init(&toggle->container_node, x, y, width, LAYOUTS_TOGGLE_HEIGHT, false, true,
                    layouts_render_menu_row);
    toggle->container_node.user_data = (void *)1;

    mixel_node_init(&toggle->label_node, 8, 11, width - TOGGLE_SWITCH_W - 20, 16, false, false,
                    layouts_render_label);
    toggle->label_node.user_data = &toggle->label_data;

    mixel_node_init(&toggle->switch_node, width - TOGGLE_SWITCH_W - 8,
                    (LAYOUTS_TOGGLE_HEIGHT - TOGGLE_SWITCH_H) / 2, TOGGLE_SWITCH_W,
                    TOGGLE_SWITCH_H, false, false, layouts_render_toggle_switch);
    toggle->switch_node.user_data = toggle;

    mixel_node_add_child(&toggle->container_node, &toggle->label_node);
    mixel_node_add_child(&toggle->container_node, &toggle->switch_node);
    if (parent) {
        mixel_node_add_child(parent, &toggle->container_node);
    }
}

void layouts_toggle_set(layouts_toggle_t *toggle, bool on) {
    toggle->on = on;
}

int layouts_toggle_flip(layouts_toggle_t *toggle) {
    bool requested = !toggle->on;

    if (toggle->on_change) {
        int ret = toggle->on_change(requested, toggle->ctx);
        if (ret != 0) {
            return ret;
        }
    }

    toggle->on = requested;
    return 0;
}

#define ROW_HEIGHT 30
#define SCROLL_PADDING 4
#define VIEWPORT_HEIGHT 112

/**
 * @brief Runs a generic Mixel menu. Blocks until an item is selected.
 *
 * @param title The text to display in the top menu bar.
 * @param font The font pointer for the labels.
 * @param items Array of caller-allocated menu items.
 * @param num_items Number of items in the array.
 * @return int The action_id of the selected item, or -1 if canceled/errored.
 */
int layouts_menu_scroll(const char *title, char top_bar_icon, const void *font, layouts_menu_item_t *items, size_t num_items) {
    mixel_node_t menu_root, clip_layer, scroll_layer, top_menu_bar;

    mixel_node_init(&menu_root, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&menu_root, &clip_layer);

    mixel_node_init(&scroll_layer, 0, 1, 128, VIEWPORT_HEIGHT, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    for (size_t i = 0; i < num_items; i++) {
        layouts_menu_item_t *item = &items[i];

        item->label_data.text = item->text;
        item->label_data.font = font;
        item->label_data.color = 0;
        item->label_data.size = 1;

        mixel_node_init(&item->container_node, 4, 4 + (i * ROW_HEIGHT), 120, 26, false, true, layouts_render_menu_row);
        item->container_node.user_data = (void *)1;

        if (item->has_bitmap) {
            mixel_node_init(&item->icon_node, 7, 7, 12, 12, false, false, layouts_render_bitmap);
            item->icon_node.user_data = &item->bitmap;
        } else {
            mixel_node_init(&item->icon_node, 7, 7, 12, 12, false, false, layouts_render_icon);
            item->icon_node.user_data = &item->icon;
        }

        mixel_node_init(&item->label_node, 25, 11, 90, 16, false, false, layouts_render_label);
        item->label_node.user_data = &item->label_data;

        mixel_node_add_child(&item->container_node, &item->label_node);
        mixel_node_add_child(&item->container_node, &item->icon_node);
        mixel_node_add_child(&scroll_layer, &item->container_node);
    }

    // top menu bar
    mixel_node_init(&top_menu_bar, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    layouts_top_bar_data_t top_bar_data = {title, top_bar_icon};
    top_menu_bar.user_data = &top_bar_data;
    mixel_node_add_child(&menu_root, &top_menu_bar);

    // flattens all newly created nodes into the internal focus array[cite: 2]
    mixel_ui_update_focus_list(&menu_root);

    mixel_anim_t scroll_anim = {0};
    int selected_action_id = -1;
    bool render_frame = false;

    struct drv2605_rom_data click_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    const struct input_hal_device *input = input_handle();

    while (1) {
        k_timeout_t wait_time = scroll_anim.active || !render_frame ? K_NO_WAIT : K_FOREVER;

        uint32_t triggered = k_event_wait(&global_events,
                                                EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                                true,
                                                wait_time);

        if (triggered & EVT_BTN_UP) {
            mixel_ui_nav_prev();
            haptics_play(&click_seq);
        }

        if (triggered & EVT_BTN_DOWN) {
            mixel_ui_nav_next();
            haptics_play(&click_seq);
        }

        if (triggered & EVT_BTN_SELECT) {
            haptics_play(&success_seq);
            input_wait(&input->select, false, 1000);

            mixel_node_t *focused_node = mixel_ui_get_focused();
            for (size_t i = 0; i < num_items; i++) {
                if (focused_node == &items[i].container_node) {
                    if (items[i].has_action_ptr) {
                        selected_action_id = items[i].action_ptr();
                    } else {
                        selected_action_id = items[i].action_id;
                    }
                    break;
                }
            }
            break;
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);

            selected_action_id = -1;
            break;
        }

        mixel_node_t *focused_node = mixel_ui_get_focused();
        if (focused_node) {
            int target_scroll_y = scroll_layer.y;
            int virtual_y = (scroll_anim.active) ? scroll_anim.end_val : scroll_layer.y;
            int screen_y = virtual_y + focused_node->y;

            if (screen_y < SCROLL_PADDING) {
                target_scroll_y = SCROLL_PADDING - focused_node->y;
            }
            else if (screen_y + focused_node->height > VIEWPORT_HEIGHT - SCROLL_PADDING) {
                target_scroll_y = (VIEWPORT_HEIGHT - SCROLL_PADDING) - (focused_node->y + focused_node->height);
            }

            if (target_scroll_y != scroll_layer.y &&
                (!scroll_anim.active || scroll_anim.end_val != target_scroll_y)) {
                mixel_anim_start(&scroll_anim, &scroll_layer.y, target_scroll_y, 300);
            }
        }

        mixel_anim_tick(&scroll_anim);

        lcd_clear(0);
        mixel_render_tree(&menu_root, 0, 0);
        lcd_update();
        render_frame = true;

        k_msleep(15);
    }

    return selected_action_id;
}

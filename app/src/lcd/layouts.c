#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include "lcd/mixel.h"
#include "lcd/lcd_prim.h"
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

    mixel_scroller_t scroller;
    mixel_scroller_init(&scroller, &scroll_layer, VIEWPORT_HEIGHT);
    int selected_action_id = -1;
    bool render_frame = false;

    struct drv2605_rom_data click_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    const struct input_hal_device *input = input_handle();

    while (1) {
        k_timeout_t wait_time = mixel_scroller_active(&scroller) || !render_frame ? K_NO_WAIT : K_FOREVER;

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

        mixel_scroller_follow_focus(&scroller, SCROLL_PADDING);
        mixel_scroller_tick(&scroller);

        lcd_clear(0);
        mixel_render_tree(&menu_root, 0, 0);
        lcd_update();
        render_frame = true;

        k_msleep(15);
    }

    return selected_action_id;
}

void layouts_section_header_init(layouts_section_header_t *header, mixel_node_t *parent, int y,
                                 const char *text) {
    header->label_data = (layouts_label_data_t){ text, &Org_01, 0, 1 };

    mixel_node_init(&header->bar_node, 4, y, 120, LAYOUTS_SECTION_HEADER_HEIGHT, false, false,
                    layouts_render_menu_row);
    header->bar_node.user_data = (void *)1;

    mixel_node_init(&header->label_node, 6, 5, 108, 8, false, false, layouts_render_label);
    header->label_node.user_data = &header->label_data;

    mixel_node_add_child(&header->bar_node, &header->label_node);
    mixel_node_add_child(parent, &header->bar_node);
}

void layouts_text_line_init(layouts_text_line_t *line, mixel_node_t *parent, int y, int height,
                            const char *text, uint8_t size) {
    line->data = (layouts_label_data_t){ text, &Org_01, 1, size };

    mixel_node_init(&line->node, 8, y, 108, height, false, false, layouts_render_label);
    line->node.user_data = &line->data;
    mixel_node_add_child(parent, &line->node);
}

/* draws str horizontally centered in a node `width` wide that starts at abs_x */
static void draw_centered_text(int abs_x, int width, int y, const char *str, uint8_t size) {
    int x1, y1, w, h;

    lcd_get_font_bounds_lc(str, &Org_01, 0, 0, size, &x1, &y1, &w, &h);
    lcd_draw_font_lc(abs_x + (width - w) / 2, y, str, &Org_01, 1, size);
}

void layouts_render_notice(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node || !node->user_data) return;

    const layouts_notice_t *notice = (const layouts_notice_t *)node->user_data;

    /* boxed title */
    int x1, y1, w, h;
    lcd_get_font_bounds_lc(notice->title, &Org_01, 0, 0, 2, &x1, &y1, &w, &h);
    int x = abs_x + (node->width - w) / 2;
    int y = abs_y + 15;
    lcd_draw_round_rect(x + x1 - 8, y + y1 - 8, w + 16, h + 16, 8, 1);
    lcd_draw_font_lc(x, y, notice->title, &Org_01, 1, 2);

    for (int i = 0; i < notice->body_count; i++) {
        draw_centered_text(abs_x, node->width, abs_y + 40 + i * 10, notice->body[i], 1);
    }

    /* the footer sits at the bottom with a gap above it */
    for (int i = 0; i < 2; i++) {
        if (notice->footer[i]) {
            draw_centered_text(abs_x, node->width, abs_y + 94 + i * 10, notice->footer[i], 1);
        }
    }
}

bool layouts_notice_confirm(const char *title, unsigned char icon, layouts_notice_t *notice,
                            int hold_ms) {
    mixel_node_t root_node, top_bar_node, content_node;
    layouts_top_bar_data_t top_bar_data = { title, icon };

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_node_init(&content_node, 0, 16, 128, 112, false, false, layouts_render_notice);
    content_node.user_data = notice;
    mixel_node_add_child(&root_node, &content_node);

    const struct input_hal_device *input = input_handle();
    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    while (1) {
        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();

        uint32_t triggered = k_event_wait(&global_events, EVT_BTN_SELECT | EVT_BTN_BACK, true,
                                          K_FOREVER);

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            return false;
        }

        if (triggered & EVT_BTN_SELECT) {
            int64_t start = k_uptime_get();

            while (input_get(&input->select)) {
                if (k_uptime_get() - start >= hold_ms) {
                    input_wait(&input->select, false, 1000);
                    return true;
                }

                haptics_play(&tick_seq);
                k_msleep(250);
            }
        }
    }
}

/**
 * Option picker: a menu of choices where one is marked as the current one, like radio buttons.
 */

#define OPTION_MAX 16

typedef struct {
    mixel_node_t container_node;
    mixel_node_t radio_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
    bool selected;
} option_row_t;

/* a ring, with a smaller dot inside it when this is the current choice */
static void render_option_radio(mixel_node_t *node, int abs_x, int abs_y) {
    const bool *selected = (const bool *)node->user_data;
    int cx = abs_x + node->width / 2;
    int cy = abs_y + node->height / 2;

    lcd_draw_circle(cx, cy, 5, 0);
    if (*selected) {
        lcd_fill_circle(cx, cy, 2, 0);
    }
}

int layouts_option_picker(const char *title, unsigned char icon, const char *const *labels, int count,
                          int selected) {
    static option_row_t rows[OPTION_MAX];
    mixel_node_t root_node, clip_layer, scroll_layer, top_bar_node;
    layouts_top_bar_data_t top_bar_data = { title, icon };

    if (count < 1 || count > OPTION_MAX) {
        return -1;
    }

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);
    mixel_node_init(&clip_layer, 0, 17, 128, VIEWPORT_HEIGHT, true, false, NULL);
    mixel_node_add_child(&root_node, &clip_layer);
    mixel_node_init(&scroll_layer, 0, 1, 128, 4 + count * ROW_HEIGHT, false, false, NULL);
    mixel_node_add_child(&clip_layer, &scroll_layer);

    for (int i = 0; i < count; i++) {
        option_row_t *row = &rows[i];

        row->selected = (i == selected);
        row->label_data = (layouts_label_data_t){ labels[i], &Org_01, 0, 1 };

        mixel_node_init(&row->container_node, 4, 4 + i * ROW_HEIGHT, 120, 26, false, true,
                        layouts_render_menu_row);
        row->container_node.user_data = (void *)1;

        mixel_node_init(&row->radio_node, 7, 7, 12, 12, false, false, render_option_radio);
        row->radio_node.user_data = &row->selected;

        mixel_node_init(&row->label_node, 25, 11, 90, 16, false, false, layouts_render_label);
        row->label_node.user_data = &row->label_data;

        mixel_node_add_child(&row->container_node, &row->label_node);
        mixel_node_add_child(&row->container_node, &row->radio_node);
        mixel_node_add_child(&scroll_layer, &row->container_node);
    }

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    /* start with the current choice focused */
    mixel_ui_update_focus_list(&root_node);
    for (int i = 0; i < selected && i < count - 1; i++) {
        mixel_ui_nav_next();
    }

    mixel_scroller_t scroller;
    mixel_scroller_init(&scroller, &scroll_layer, VIEWPORT_HEIGHT);
    mixel_scroller_follow_focus(&scroller, SCROLL_PADDING);
    /* no scroll animation on the first frame */
    scroll_layer.y = scroller.target_y;
    mixel_scroller_sync(&scroller);

    struct drv2605_rom_data click_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    const struct input_hal_device *input = input_handle();

    int result = -1;
    bool render_frame = false;

    while (1) {
        k_timeout_t wait_time = mixel_scroller_active(&scroller) || !render_frame ? K_NO_WAIT : K_FOREVER;

        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                          true, wait_time);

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

            mixel_node_t *focused = mixel_ui_get_focused();
            for (int i = 0; i < count; i++) {
                if (focused == &rows[i].container_node) {
                    result = i;
                    break;
                }
            }
            break;
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        mixel_scroller_follow_focus(&scroller, SCROLL_PADDING);
        mixel_scroller_tick(&scroller);

        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();
        render_frame = true;

        k_msleep(15);
    }

    return result;
}

/**
 * Value pickers (time, date): a few number fields shown as one line of big digits, the field being
 * edited is underlined and named above the digits.
 */

#define PICKER_MAX_FIELDS 3

typedef struct {
    int value;
    int min;
    int max;
    int digits;
    const char *caption;
} picker_field_t;

typedef struct {
    picker_field_t field[PICKER_MAX_FIELDS];
    int count;
    int current;
    char separator;
    uint8_t size;
} picker_state_t;

/* x distance from the start of str to where character index `count` begins */
static int text_offset(const char *str, int count, int size) {
    int x = 0;

    for (int i = 0; i < count; i++) {
        x += Org_01.glyph[str[i] - Org_01.first].xAdvance * size;
    }
    return x;
}

/* width of the pixels actually drawn for the first `count` characters, no trailing spacing */
static int text_width(const char *str, int count, int size) {
    const GFXglyph *last = &Org_01.glyph[str[count - 1] - Org_01.first];

    return text_offset(str, count - 1, size) + (last->xOffset + last->width) * size;
}

static int centered_x(const char *str, int size) {
    return (DISP_WIDTH - text_width(str, strlen(str), size)) / 2;
}

static void render_picker(mixel_node_t *node, int abs_x, int abs_y) {
    const picker_state_t *state = (const picker_state_t *)node->user_data;
    int size = state->size;
    char text[16];
    int len = 0;
    int field_start[PICKER_MAX_FIELDS];

    for (int i = 0; i < state->count; i++) {
        const picker_field_t *f = &state->field[i];

        if (i > 0) {
            text[len++] = state->separator;
        }
        field_start[i] = len;
        len += snprintf(&text[len], sizeof(text) - len, "%0*d", f->digits, f->value);
    }

    int x = abs_x + (node->width - text_width(text, len, size)) / 2;
    lcd_draw_font_lc(x, abs_y, text, &Org_01, 1, size);

    /* which field is being edited, centered above the digits */
    const picker_field_t *cur = &state->field[state->current];
    lcd_draw_font_lc(abs_x + centered_x(cur->caption, 1), abs_y - 14, cur->caption, &Org_01, 1, 1);

    /* underline the digits being edited, a few pixels below their bottom edge (digits are 5 rows) */
    int first = field_start[state->current];
    int last = first + cur->digits - 1;
    int x0 = x + text_offset(text, first, size);
    int x1 = x + text_offset(text, last, size) + text_width(text + last, 1, size);
    lcd_fill_rect(x0, abs_y + 5 * size + 3, x1 - x0, 2, 1);
}

/*
 * Runs the picker. UP/DOWN change the current field (wrapping), SELECT moves to the next field and
 * confirms after the last one, BACK cancels. `valid` (may be NULL) can refuse a confirm.
 */
static bool run_picker(const char *title, unsigned char icon, picker_state_t *state,
                       bool (*valid)(const picker_state_t *state)) {
    mixel_node_t root_node, top_bar_node, digits_node, hint1_node, hint2_node;
    layouts_top_bar_data_t top_bar_data = { title, icon };
    layouts_label_data_t hint1 = { "UP/DOWN: CHANGE", &Org_01, 1, 1 };
    layouts_label_data_t hint2 = { "SELECT: NEXT / OK", &Org_01, 1, 1 };

    mixel_node_init(&root_node, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    /* the digits are centered on the middle of the area below the top bar */
    mixel_node_init(&digits_node, 0, 72 - (5 * state->size) / 2, 128, 5 * state->size + 8, false,
                    false, render_picker);
    digits_node.user_data = state;
    mixel_node_add_child(&root_node, &digits_node);

    mixel_node_init(&hint1_node, centered_x(hint1.text, 1), 104, 112, 6, false, false,
                    layouts_render_label);
    hint1_node.user_data = &hint1;
    mixel_node_add_child(&root_node, &hint1_node);

    mixel_node_init(&hint2_node, centered_x(hint2.text, 1), 114, 112, 6, false, false,
                    layouts_render_label);
    hint2_node.user_data = &hint2;
    mixel_node_add_child(&root_node, &hint2_node);

    const struct input_hal_device *input = input_handle();
    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    bool confirmed = false;

    while (1) {
        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();

        /* sleeps until a button is pressed, nothing redraws on its own */
        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                          true, K_FOREVER);
        picker_field_t *f = &state->field[state->current];
        int range = f->max - f->min + 1;

        if (triggered & EVT_BTN_UP) {
            f->value = f->min + (f->value - f->min + 1) % range;
            haptics_play(&tick_seq);
        }

        if (triggered & EVT_BTN_DOWN) {
            f->value = f->min + (f->value - f->min + range - 1) % range;
            haptics_play(&tick_seq);
        }

        if (triggered & EVT_BTN_SELECT) {
            input_wait(&input->select, false, 1000);

            if (state->current < state->count - 1) {
                state->current++;
                haptics_play(&tick_seq);
            } else if (valid && !valid(state)) {
                haptics_play(&back_seq);
            } else {
                haptics_play(&success_seq);
                confirmed = true;
                break;
            }
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }
    }

    return confirmed;
}

static bool time_is_not_zero(const picker_state_t *state) {
    return state->field[0].value != 0 || state->field[1].value != 0;
}

bool layouts_time_picker(const char *title, unsigned char icon, bool reject_zero, int *hour, int *minute) {
    picker_state_t state = {
        .field = {
            { *hour,   0, 23, 2, "HOURS"   },
            { *minute, 0, 59, 2, "MINUTES" },
        },
        .count = 2,
        .separator = ':',
        .size = 4,
    };

    if (!run_picker(title, icon, &state, reject_zero ? time_is_not_zero : NULL)) {
        return false;
    }

    *hour = state.field[0].value;
    *minute = state.field[1].value;
    return true;
}

static int days_in_month(int month, int year) {
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;

    return days[month - 1] + (month == 2 && leap ? 1 : 0);
}

/* refuses dates that do not exist, like the 31st of February */
static bool date_exists(const picker_state_t *state) {
    return state->field[0].value <= days_in_month(state->field[1].value, state->field[2].value);
}

bool layouts_date_picker(const char *title, unsigned char icon, int *day, int *month, int *year) {
    picker_state_t state = {
        .field = {
            { *day,   1,    31,   2, "DAY"   },
            { *month, 1,    12,   2, "MONTH" },
            { *year,  2000, 2099, 4, "YEAR"  },
        },
        .count = 3,
        .separator = '/',
        .size = 2,
    };

    if (!run_picker(title, icon, &state, date_exists)) {
        return false;
    }

    *day = state.field[0].value;
    *month = state.field[1].value;
    *year = state.field[2].value;
    return true;
}

#pragma once

#include "mixel.h"
#include <stdbool.h>

typedef struct {
    const char *text;
    const GFXfont *font;
    int color;
    uint8_t size;
} layouts_label_data_t;

typedef struct {
    const char *text;

    bool has_action_ptr;
    union {
        int action_id;
        int (*action_ptr)(void);
    };

    bool has_bitmap;
    union {
        unsigned char icon;
        uint8_t *bitmap; // A 4-byte pointer, NOT an 18-byte array
    };

    mixel_node_t container_node;
    mixel_node_t icon_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} layouts_menu_item_t;

typedef struct {
    const char *label;
    unsigned char icon;
} layouts_top_bar_data_t;

void layouts_render_top_bar(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_icon(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_bitmap(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_label(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_fill_rect(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_fill_rect_round(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_rect(mixel_node_t *node, int abs_x, int abs_y);
void layouts_render_menu_row(mixel_node_t *node, int abs_x, int abs_y);

int layouts_menu_scroll(const char *title, char top_bar_icon, const void *font, layouts_menu_item_t *items, size_t num_items);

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
    int action_id;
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

int layouts_menu_scroll(const char *title, char top_bar_icon, const void *font, layouts_menu_item_t *items, size_t num_items);

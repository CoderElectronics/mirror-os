#ifndef LAYOUTS_H
#define LAYOUTS_H

#include "mixel.h"

typedef struct {
    const char *text;
    const GFXfont *font;
    int color;
    uint8_t size;
} layouts_label_data_t;

typedef struct {
    const char *text;
    unsigned char icon;
    int action_id;

    mixel_node_t container_node;
    mixel_node_t icon_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} layouts_menu_item_t;

typedef struct {
    const char *label;
    unsigned char icon;
} layouts_top_bar_data_t;

int layouts_menu_scroll(const char *title, const void *font, layouts_menu_item_t *items, size_t num_items);

#endif // MIXEL_MENU_H

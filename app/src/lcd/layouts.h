#ifndef LAYOUTS_H
#define LAYOUTS_H

#include "mixel.h"

typedef struct {
    const char *text;
    const GFXfont *font;
    int color;
    uint8_t size;
} mixel_label_data_t;

typedef struct {
    const char *text;
    unsigned char icon;
    int action_id;

    mixel_node_t container_node;
    mixel_node_t icon_node;
    mixel_node_t label_node;
    mixel_label_data_t label_data;
} mixel_menu_item_t;

int layouts_menu_scroll(const char *title, const void *font, mixel_menu_item_t *items, size_t num_items);

#endif // MIXEL_MENU_H

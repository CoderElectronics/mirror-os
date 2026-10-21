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

/**
 * A menu-row style toggle switch: label on the left, switch on the right, focus ring when
 * focused. Place it like any other node and flip it on a select press.
 *
 * on_change is called with the requested state; return 0 to accept it, or a negative error
 * to leave the switch where it was.
 */
typedef struct layouts_toggle_s layouts_toggle_t;

struct layouts_toggle_s {
    const char *text;
    bool on;
    int (*on_change)(bool on, void *ctx);
    void *ctx;

    mixel_node_t container_node;
    mixel_node_t label_node;
    mixel_node_t switch_node;
    layouts_label_data_t label_data;
};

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
void layouts_render_toggle_switch(mixel_node_t *node, int abs_x, int abs_y);

/* The row is LAYOUTS_TOGGLE_HEIGHT tall, parent is the node it gets added to (may be NULL). */
#define LAYOUTS_TOGGLE_HEIGHT 26

void layouts_toggle_init(layouts_toggle_t *toggle, mixel_node_t *parent, int x, int y, int width,
                         const GFXfont *font, const char *text, bool on,
                         int (*on_change)(bool on, void *ctx), void *ctx);
void layouts_toggle_set(layouts_toggle_t *toggle, bool on);
/* Returns 0 if the toggle flipped, or the error from on_change if it refused. */
int layouts_toggle_flip(layouts_toggle_t *toggle);

int layouts_menu_scroll(const char *title, char top_bar_icon, const void *font, layouts_menu_item_t *items, size_t num_items);

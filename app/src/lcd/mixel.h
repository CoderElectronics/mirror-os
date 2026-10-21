#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "lcd_prim.h"

/**
 * Mixel core node graph API
 */

// Forward declaration of the node structure
typedef struct mixel_node_s mixel_node_t;

// Function pointer for rendering a specific widget type
typedef void (*mixel_render_fn)(mixel_node_t *node, int absolute_x, int absolute_y);

struct mixel_node_s {
    int x, y;
    int width, height;
    bool clip_enabled;
    bool focusable;
    bool is_focused;
    mixel_node_t *child;
    mixel_node_t *next;
    mixel_render_fn render;
    void *user_data;
};

void mixel_node_init(mixel_node_t *node, int x, int y, int w, int h, bool clip, bool focusable, mixel_render_fn render);
void mixel_node_add_child(mixel_node_t *parent, mixel_node_t *child);
void mixel_render_tree(mixel_node_t *root, int offset_x, int offset_y);
void mixel_render_dirty_tree(mixel_node_t *node, int offset_x, int offset_y, int dirty_x, int dirty_y, int dirty_w, int dirty_h);

/**
 * Mixel focus controller functionality
 */

void mixel_node_set_focusable(mixel_node_t *node, bool focusable);
void mixel_node_set_focused(mixel_node_t *node, bool focused);
void mixel_ui_update_focus_list(mixel_node_t *root);
void mixel_ui_nav_next(void);
void mixel_ui_nav_prev(void);
mixel_node_t* mixel_ui_get_focused(void);

/**
 * Mixel animation functionality
 */

typedef struct mixel_anim_s {
    int *target;               // Pointer to the integer being animated (e.g., &node->y)
    int start_val;             // Value when the animation started
    int end_val;               // Final target value
    int64_t start_time;        // Zephyr uptime when started
    int duration_ms;           // How long the animation should take
    bool active;               // Is it currently running?
    struct mixel_anim_s *next; // Pointer to chain multiple animations
} mixel_anim_t;

void mixel_anim_start(mixel_anim_t *anim, int *target, int end_val, int duration_ms);
void mixel_anim_tick(mixel_anim_t *head);

/**
 * Mixel vertical scroller: animated scrolling of a tall layer (a child of a clipping layer) inside
 * a viewport. Two ways to drive it, both share the animation and bookkeeping:
 *
 *  - focus driven (menus): call mixel_scroller_follow_focus() after moving focus and the layer
 *    scrolls just enough to keep the focused node on screen.
 *  - step driven (pages with text): mixel_scroller_scroll_by() moves by a fixed step, clamped to
 *    the layer's height, and mixel_scroller_at_bottom() says when to hand over to focus
 *    navigation.
 *
 * Call mixel_scroller_tick() once per frame and keep rendering while mixel_scroller_active().
 */
typedef struct {
    mixel_node_t *layer;
    int viewport_h;
    int target_y; /* where the layer is heading, or resting */
    mixel_anim_t anim;
} mixel_scroller_t;

void mixel_scroller_init(mixel_scroller_t *s, mixel_node_t *layer, int viewport_h);

/* The layer was rebuilt (re-initialised) while the scroller was in use, forget any animation. */
void mixel_scroller_sync(mixel_scroller_t *s);

/* The most the layer can be scrolled, its y is between this and 0. */
int mixel_scroller_min_y(const mixel_scroller_t *s);
bool mixel_scroller_active(const mixel_scroller_t *s);
bool mixel_scroller_at_top(const mixel_scroller_t *s);
bool mixel_scroller_at_bottom(const mixel_scroller_t *s);

void mixel_scroller_scroll_to(mixel_scroller_t *s, int y);
void mixel_scroller_scroll_by(mixel_scroller_t *s, int dy);
void mixel_scroller_follow_focus(mixel_scroller_t *s, int padding);
void mixel_scroller_tick(mixel_scroller_t *s);

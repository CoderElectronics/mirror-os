#include <stddef.h>
#include <stdbool.h>
#include <zephyr/kernel.h>

#include "mixel.h"
#include "lcd_hal.h"

/* more complex UIs may need a larger focusable nodelist */
#define MAX_FOCUSABLE_NODES 32

static mixel_node_t *focus_list[MAX_FOCUSABLE_NODES];
static int focus_count = 0;
static int focus_index = 0;

/**
 * Initializes a mixel node with the given parameters
 *
 * @param node The node to initialize
 * @param x The x-coordinate of the node
 * @param y The y-coordinate of the node
 * @param w The width of the node
 * @param h The height of the node
 * @param clip Whether the node should be clipped to the display bounds
 * @param focusable Whether the node should be focusable
 * @param render The render function for the node
 */
void mixel_node_init(mixel_node_t *node, int x, int y, int w, int h, bool clip, bool focusable, mixel_render_fn render) {
    if (!node) return;
    node->x = x;
    node->y = y;
    node->width = w;
    node->height = h;
    node->clip_enabled = clip;
    node->focusable = focusable;
    node->is_focused = false;
    node->child = NULL;
    node->next = NULL;
    node->render = render;
    node->user_data = NULL;
}

/**
 * Adds a child node to the parent node
 *
 * @param parent The parent node
 * @param child The child node to add
 */
void mixel_node_add_child(mixel_node_t *parent, mixel_node_t *child) {
    if (!parent || !child) return;

    if (!parent->child) {
        parent->child = child;
    } else {
        mixel_node_t *current = parent->child;
        while (current->next) {
            current = current->next;
        }
        current->next = child;
    }
}

/**
 * Renders the node and its children
 *
 * @param node The node to render
 * @param offset_x The x-offset for the node
 * @param offset_y The y-offset for the node
 */
void mixel_render_tree(mixel_node_t *node, int offset_x, int offset_y) {
    if (!node) return;

    int abs_x = offset_x + node->x;
    int abs_y = offset_y + node->y;

    if (node->clip_enabled) {
        lcd_set_clip(abs_x, abs_y, node->width, node->height);
    }

    if (node->render) {
        node->render(node, abs_x, abs_y);
    }

    mixel_node_t *child = node->child;
    while (child) {
        mixel_render_tree(child, abs_x, abs_y);
        child = child->next;
    }

    if (node->clip_enabled) {
        lcd_set_clip(0, 0, DISP_WIDTH, DISP_HEIGHT);
    }
}

/**
 * Helper to check if two rects intersect
 */
static bool rects_intersect(int x1, int y1, int w1, int h1,
                            int x2, int y2, int w2, int h2) {
    return !(x2 >= x1 + w1 ||
             x2 + w2 <= x1 ||
             y2 >= y1 + h1 ||
             y2 + h2 <= y1);
}

/**
 * Renders the node and its children, but only if the node is dirty
 *
 * @param node The node to render
 * @param offset_x The x-offset for the node
 * @param offset_y The y-offset for the node
 * @param dirty_x The x-coordinate of the dirty region
 * @param dirty_y The y-coordinate of the dirty region
 * @param dirty_w The width of the dirty region
 * @param dirty_h The height of the dirty region
 */
void mixel_render_dirty_tree(mixel_node_t *node, int offset_x, int offset_y,
                             int dirty_x, int dirty_y, int dirty_w, int dirty_h) {
    if (!node) return;

    int abs_x = offset_x + node->x;
    int abs_y = offset_y + node->y;

    if (rects_intersect(abs_x, abs_y, node->width, node->height,
                        dirty_x, dirty_y, dirty_w, dirty_h)) {

        if (node->render) {
            node->render(node, abs_x, abs_y);
        }

        mixel_node_t *child = node->child;
        while (child) {
            mixel_render_dirty_tree(child, abs_x, abs_y, dirty_x, dirty_y, dirty_w, dirty_h);
            child = child->next;
        }
    }
}

/**
 * Sets the focusable state of the node
 *
 * @param node The node to set
 * @param focusable Whether the node should be focusable
 */
void mixel_node_set_focusable(mixel_node_t *node, bool focusable) {
    if (node) node->focusable = focusable;
}

/**
 * Sets the focused state of the node
 *
 * @param node The node to set
 * @param focused Whether the node should be focused
 */
void mixel_node_set_focused(mixel_node_t *node, bool focused) {
    if (node) node->is_focused = focused;
}

/**
 * Traverses the node tree and builds the focus list
 *
 * @param node The node to traverse
 */
static void traverse_and_build_focus(mixel_node_t *node) {
    if (!node) return;

    if (node->focusable && focus_count < MAX_FOCUSABLE_NODES) {
        focus_list[focus_count++] = node;
    }

    traverse_and_build_focus(node->child);
    traverse_and_build_focus(node->next);
}

/**
 * Updates the focus list for the UI
 *
 * @param root The root node of the UI
 */
void mixel_ui_update_focus_list(mixel_node_t *root) {
    focus_count = 0;
    focus_index = 0;
    traverse_and_build_focus(root);

    if (focus_count > 0) {
        // Clamp index if the UI changed and the list shrank
        if (focus_index >= focus_count) focus_index = focus_count - 1;

        // Reset all states, setting only the current index to focused
        for (int i = 0; i < focus_count; i++) {
            focus_list[i]->is_focused = (i == focus_index);
        }
    } else {
        focus_index = 0;
    }
}

/**
 * Navigates to the next focusable node
 */
void mixel_ui_nav_next(void) {
    if (focus_count == 0) return;

    if (focus_index < focus_count - 1) {
        focus_list[focus_index]->is_focused = false;
        focus_index++;
        focus_list[focus_index]->is_focused = true;
    }
}

/**
 * Navigates to the previous focusable node
 */
void mixel_ui_nav_prev(void) {
    if (focus_count == 0) return;

    if (focus_index > 0) {
        focus_list[focus_index]->is_focused = false;
        focus_index--;
        focus_list[focus_index]->is_focused = true;
    }
}

/**
 * Returns the currently focused node
 */
mixel_node_t* mixel_ui_get_focused(void) {
    if (focus_count > 0 && focus_index < focus_count) {
        return focus_list[focus_index];
    }
    return NULL;
}

/**
 * Starts an animation
 *
 * @param anim The animation to start
 * @param target The target value to animate
 * @param end_val The end value of the animation
 * @param duration_ms The duration of the animation in milliseconds
 */
void mixel_anim_start(mixel_anim_t *anim, int *target, int end_val, int duration_ms) {
    if (!anim || !target) return;

    if (*target == end_val) {
        anim->active = false;
        return;
    }

    anim->target = target;
    anim->start_val = *target;
    anim->end_val = end_val;
    anim->duration_ms = duration_ms;
    anim->start_time = k_uptime_get();
    anim->active = true;
}

/**
 * Ticks the animation
 *
 * @param head The head of the animation list
 */
#define SCROLL_DURATION_MS 300

void mixel_scroller_init(mixel_scroller_t *s, mixel_node_t *layer, int viewport_h) {
    s->layer = layer;
    s->viewport_h = viewport_h;
    s->target_y = layer->y;
    s->anim = (mixel_anim_t){0};
}

void mixel_scroller_sync(mixel_scroller_t *s) {
    s->target_y = s->layer->y;
    s->anim.active = false;
}

int mixel_scroller_min_y(const mixel_scroller_t *s) {
    int min_y = s->viewport_h - s->layer->height;

    return min_y < 0 ? min_y : 0;
}

bool mixel_scroller_active(const mixel_scroller_t *s) {
    return s->anim.active;
}

bool mixel_scroller_at_top(const mixel_scroller_t *s) {
    return s->target_y >= 0;
}

bool mixel_scroller_at_bottom(const mixel_scroller_t *s) {
    return s->target_y <= mixel_scroller_min_y(s);
}

static void scroller_start(mixel_scroller_t *s, int y) {
    s->target_y = y;
    mixel_anim_start(&s->anim, &s->layer->y, y, SCROLL_DURATION_MS);
}

void mixel_scroller_scroll_to(mixel_scroller_t *s, int y) {
    int min_y = mixel_scroller_min_y(s);

    scroller_start(s, y < min_y ? min_y : (y > 0 ? 0 : y));
}

void mixel_scroller_scroll_by(mixel_scroller_t *s, int dy) {
    mixel_scroller_scroll_to(s, s->target_y + dy);
}

void mixel_scroller_follow_focus(mixel_scroller_t *s, int padding) {
    mixel_node_t *focused = mixel_ui_get_focused();
    if (!focused) {
        return;
    }

    int target = s->layer->y;
    int virtual_y = s->anim.active ? s->anim.end_val : s->layer->y;
    int screen_y = virtual_y + focused->y;

    if (screen_y < padding) {
        target = padding - focused->y;
    } else if (screen_y + focused->height > s->viewport_h - padding) {
        target = (s->viewport_h - padding) - (focused->y + focused->height);
    }

    if (target != s->layer->y && (!s->anim.active || s->anim.end_val != target)) {
        scroller_start(s, target);
    }
}

void mixel_scroller_tick(mixel_scroller_t *s) {
    mixel_anim_tick(&s->anim);
}

void mixel_anim_tick(mixel_anim_t *head) {
    int64_t now = k_uptime_get();
    mixel_anim_t *current = head;

    while (current) {
        if (current->active && current->target) {
            int64_t elapsed = now - current->start_time;

            if (elapsed >= current->duration_ms) {
                *current->target = current->end_val;
                current->active = false;
            } else {
                float t = (float)elapsed / (float)current->duration_ms;
                float ease_out = t * (2.0f - t);

                int delta = current->end_val - current->start_val;
                *current->target = current->start_val + (int)(ease_out * delta);
            }
        }
        current = current->next;
    }
}

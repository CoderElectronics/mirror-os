#include "mixel.h"
#include "lcd_hal.h"
#include <stddef.h>
#include <stdbool.h>

#define MAX_FOCUSABLE_NODES 32
static mixel_node_t *focus_list[MAX_FOCUSABLE_NODES];
static int focus_count = 0;
static int focus_index = 0;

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

void mixel_render_tree(mixel_node_t *node, int offset_x, int offset_y) {
    if (!node) return;

    int abs_x = offset_x + node->x;
    int abs_y = offset_y + node->y;

    // 1. If this container requests clipping, enforce it at the hardware level
    if (node->clip_enabled) {
        lcd_set_clip(abs_x, abs_y, node->width, node->height);
    }

    // 2. Render this specific node's background/content
    if (node->render) {
        node->render(node, abs_x, abs_y);
    }

    // 3. Render all children (they will be subject to the hardware clip if enabled)
    mixel_node_t *child = node->child;
    while (child) {
        mixel_render_tree(child, abs_x, abs_y);
        child = child->next;
    }

    // 4. Reset the clip mask to full screen after finishing this node's branch
    // Note: If you ever nest multiple clipped containers, you would need a clip stack here.
    if (node->clip_enabled) {
        lcd_set_clip(0, 0, DISP_WIDTH, DISP_HEIGHT);
    }
}

static bool rects_intersect(int x1, int y1, int w1, int h1,
                            int x2, int y2, int w2, int h2) {
    return !(x2 >= x1 + w1 ||
             x2 + w2 <= x1 ||
             y2 >= y1 + h1 ||
             y2 + h2 <= y1);
}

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

void mixel_node_set_focusable(mixel_node_t *node, bool focusable) {
    if (node) node->focusable = focusable;
}

void mixel_node_set_focused(mixel_node_t *node, bool focused) {
    if (node) node->is_focused = focused;
}

static void traverse_and_build_focus(mixel_node_t *node) {
    if (!node) return;

    if (node->focusable && focus_count < MAX_FOCUSABLE_NODES) {
        focus_list[focus_count++] = node;
    }

    traverse_and_build_focus(node->child);
    traverse_and_build_focus(node->next);
}

void mixel_ui_update_focus_list(mixel_node_t *root) {
    focus_count = 0;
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

void mixel_ui_nav_next(void) {
    if (focus_count == 0) return;
    focus_list[focus_index]->is_focused = false;
    focus_index = (focus_index + 1) % focus_count; // Wrap around to top
    focus_list[focus_index]->is_focused = true;
}

void mixel_ui_nav_prev(void) {
    if (focus_count == 0) return;
    focus_list[focus_index]->is_focused = false;
    focus_index = (focus_index - 1 + focus_count) % focus_count; // Wrap around to bottom
    focus_list[focus_index]->is_focused = true;
}

mixel_node_t* mixel_ui_get_focused(void) {
    if (focus_count > 0 && focus_index < focus_count) {
        return focus_list[focus_index];
    }
    return NULL;
}


/*
// TODO: test
void mixel_anim_start(mixel_anim_t *anim, int *target, int end_val, int duration_ms) {
    if (!anim || !target) return;
    anim->target = target;
    anim->start_val = *target; // Current value becomes the start
    anim->end_val = end_val;
    anim->duration_ms = duration_ms;
    anim->start_time = k_uptime_get();
    anim->active = true;
}

// TODO: test
void mixel_anim_tick(mixel_anim_t *head) {
    int64_t now = k_uptime_get();
    mixel_anim_t *current = head;

    while (current) {
        if (current->active && current->target) {
            int64_t elapsed = now - current->start_time;

            if (elapsed >= current->duration_ms) {
                // Animation finished
                *current->target = current->end_val;
                current->active = false;
            } else {
                // Linear interpolation: current = start + ((end - start) * (elapsed / duration))
                float progress = (float)elapsed / (float)current->duration_ms;
                int delta = current->end_val - current->start_val;
                *current->target = current->start_val + (int)(progress * delta);
            }
        }
        current = current->next;
    }
}
*/

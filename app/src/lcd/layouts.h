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

/**
 * Building blocks for status pages (Activity, Elevation, Battery): a filled section header bar and
 * a line of text, placed inside a scroll layer or clipping layer.
 *
 * Header: 120 x 14 bar at x=4 with the text inverted on it. Text line: starts at x=8, 108 wide,
 * drawn in the ink colour with the given size. `text` is not copied, it can be rewritten in place
 * to change what the line shows.
 */
typedef struct {
    mixel_node_t bar_node;
    mixel_node_t label_node;
    layouts_label_data_t label_data;
} layouts_section_header_t;

typedef struct {
    mixel_node_t node;
    layouts_label_data_t data;
} layouts_text_line_t;

#define LAYOUTS_SECTION_HEADER_HEIGHT 14

void layouts_section_header_init(layouts_section_header_t *header, mixel_node_t *parent, int y,
                                 const char *text);
void layouts_text_line_init(layouts_text_line_t *line, mixel_node_t *parent, int y, int height,
                            const char *text, uint8_t size);

/**
 * Full screen notice content (firmware update, ship mode warning): a boxed title in large text,
 * a few lines of text under it, and one or two lines pinned near the bottom for the instruction on
 * how to continue. Everything is centered. Put a node of the content area's size (below the top
 * bar, normally x=0 y=16 128x112) with layouts_render_notice() as its render function and a
 * pointer to this struct as its user_data. The strings are not copied, so a footer line can be
 * changed between frames, for example to show an error.
 */
typedef struct {
    const char *title;
    const char *const *body;
    int body_count;
    const char *footer[2]; /* either may be NULL */
} layouts_notice_t;

void layouts_render_notice(mixel_node_t *node, int abs_x, int abs_y);

/**
 * A full screen confirmation built on the notice: top bar, the notice content, and a confirm by
 * holding SELECT for hold_ms (with a haptic tick while it is held, letting go early starts over).
 * BACK cancels. Blocks until one of those. The notice (and its strings) must stay valid while it
 * is open.
 *
 * Returns true once SELECT has been held for hold_ms, false if the user backed out. The caller does
 * the action; it can change the notice's footer and call this again to show a failure.
 */
bool layouts_notice_confirm(const char *title, unsigned char icon, layouts_notice_t *notice,
                            int hold_ms);

/**
 * Full screen list of choices where one is the current one, drawn like radio buttons: a ring on
 * every row, with a smaller dot inside the ring of the current choice. UP/DOWN move, SELECT
 * chooses the focused row, BACK cancels. Starts with the current choice focused. Blocks until one
 * of those.
 *
 * labels holds `count` strings (1 to 16) that must stay valid while the screen is open, `selected`
 * is the index of the current choice. Returns the index of the chosen row (also if it is the
 * current one), or -1 if the user backed out.
 */
int layouts_option_picker(const char *title, unsigned char icon, const char *const *labels, int count,
                          int selected);

/**
 * Full screen time picker: hours, then minutes, with the digits centered and the field being
 * edited underlined. UP/DOWN change the value (wrapping), SELECT moves from hours to minutes and
 * then confirms, BACK cancels. Blocks until one of those.
 *
 * hour and minute hold the starting value and, if confirmed, the result. With reject_zero a
 * 00:00 result is refused (for timer lengths). Returns true if the user confirmed.
 */
bool layouts_time_picker(const char *title, unsigned char icon, bool reject_zero, int *hour, int *minute);

/**
 * Full screen date picker, same controls as the time picker: day, then month, then year (2000 to
 * 2099), shown as DD/MM/YYYY. Dates that do not exist (31/02) are refused on confirm.
 *
 * day, month (1-12) and year hold the starting value and, if confirmed, the result. Returns true
 * if the user confirmed.
 */
bool layouts_date_picker(const char *title, unsigned char icon, int *day, int *month, int *year);

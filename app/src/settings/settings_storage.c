#include <errno.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>

#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/lcd_hal.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "global_events.h"
#include "storage_helpers.h"
#include "config_store.h"

enum {
    SETTINGS_STORAGE_ERASE_ALL = 1,
    SETTINGS_STORAGE_ERASE_FACES,
    SETTINGS_STORAGE_ERASE_APPS,
};

#define BTN_COUNT   3
#define BTN_HEIGHT  22
#define BTN_SPACING 24
#define BTN_Y       58

static layouts_menu_item_t buttons[BTN_COUNT] = {
    {.text = "Erase All",   .icon = ICON_DELETE,     .action_id = SETTINGS_STORAGE_ERASE_ALL},
    {.text = "Erase Faces", .icon = ICON_CLOCK,      .action_id = SETTINGS_STORAGE_ERASE_FACES},
    {.text = "Erase Apps",  .icon = ICON_GRID_MIXED, .action_id = SETTINGS_STORAGE_ERASE_APPS},
};

/* how long SELECT has to be held to confirm an erase */
#define ERASE_HOLD_MS 2000

/* Erasing is destructive, so ask first: hold SELECT to erase, BACK cancels. */
static bool confirm_erase(int selection)
{
    static const char *const all_body[] = { "Deletes all faces,", "apps and settings." };
    static const char *const faces_body[] = { "Deletes all", "installed faces." };
    static const char *const apps_body[] = { "Deletes all", "installed apps." };

    layouts_notice_t notice = {
        .title = "WARNING",
        .body_count = 2,
        .footer = { "Hold SELECT to erase", "BACK to cancel" },
    };

    switch (selection) {
        case SETTINGS_STORAGE_ERASE_ALL:
            notice.body = all_body;
            break;
        case SETTINGS_STORAGE_ERASE_FACES:
            notice.body = faces_body;
            break;
        default:
            notice.body = apps_body;
            break;
    }

    return layouts_notice_confirm("Are you sure?", ICON_DELETE, &notice, ERASE_HOLD_MS);
}


static int erase_path(const char *dir)
{
    int ret = check_create_dir(dir);

    return ret ? ret : erase_dir(dir);
}

static void erase_selected(int selection)
{
    switch (selection) {
        case SETTINGS_STORAGE_ERASE_ALL:
            erase_dir("/ext_storage");
            /* the config lives on the internal partition, so it needs its own erase */
            config_store_erase_all(config_store_handle());
            break;
        case SETTINGS_STORAGE_ERASE_FACES:
            erase_path("/ext_storage/faces");
            break;
        case SETTINGS_STORAGE_ERASE_APPS:
            erase_path("/ext_storage/apps");
            break;
    }
}

/* Storage usage bar widget; user_data points to an int percent (0-100) */
static void render_usage_bar(mixel_node_t *node, int abs_x, int abs_y)
{
    int percent = *(int *)node->user_data;
    int fill_w = (node->width - 4) * percent / 100;

    lcd_draw_rect(abs_x, abs_y, node->width, node->height, 1);
    lcd_fill_rect(abs_x + 2, abs_y + 2, fill_w, node->height - 4, 1);
}

/* Refresh the usage percent and the "used / total" text */
static void read_usage(int *percent, char *text, size_t text_size)
{
    struct fs_statvfs sbuf;
    uint64_t total = 0, used = 0;

    if (fs_statvfs("/ext_storage", &sbuf) == 0) {
        total = (uint64_t)sbuf.f_blocks * sbuf.f_frsize;
        used = (uint64_t)(sbuf.f_blocks - sbuf.f_bfree) * sbuf.f_frsize;
    }

    /* hundredths of a MB */
    unsigned int used_h = (unsigned int)(used * 100 / (1024 * 1024));
    unsigned int total_h = (unsigned int)(total * 100 / (1024 * 1024));

    *percent = total ? (int)(used * 100 / total) : 0;
    snprintf(text, text_size, "%u.%02u / %u.%02u MB",
             used_h / 100, used_h % 100, total_h / 100, total_h % 100);
}

int settings_storage() {
    mixel_node_t root, top_bar, usage_bar, usage_label_node;
    layouts_top_bar_data_t top_bar_data = {"Storage", ICON_DOWNLOAD_CLOUD};
    layouts_label_data_t usage_label = {.font = &Org_01, .color = 1, .size = 1};
    char usage_text[32];
    int usage_percent = 0;

    mixel_node_init(&root, 0, 0, DISP_WIDTH, DISP_HEIGHT, false, false, NULL);

    mixel_node_init(&top_bar, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar.user_data = &top_bar_data;
    mixel_node_add_child(&root, &top_bar);

    mixel_node_init(&usage_bar, 8, 22, 112, 14, false, false, render_usage_bar);
    usage_bar.user_data = &usage_percent;
    mixel_node_add_child(&root, &usage_bar);

    mixel_node_init(&usage_label_node, 8, 42, 112, 8, false, false, layouts_render_label);
    usage_label.text = usage_text;
    usage_label_node.user_data = &usage_label;
    mixel_node_add_child(&root, &usage_label_node);

    for (int i = 0; i < BTN_COUNT; i++) {
        layouts_menu_item_t *b = &buttons[i];

        b->label_data = (layouts_label_data_t){.text = b->text, .font = &Org_01, .color = 0, .size = 1};

        mixel_node_init(&b->container_node, 4, BTN_Y + i * BTN_SPACING - 4, 120, BTN_HEIGHT, false, true, layouts_render_menu_row);
        b->container_node.user_data = (void *)1;

        mixel_node_init(&b->icon_node, 7, 5, 12, 12, false, false, layouts_render_icon);
        b->icon_node.user_data = &b->icon;

        mixel_node_init(&b->label_node, 25, 9, 90, 16, false, false, layouts_render_label);
        b->label_node.user_data = &b->label_data;

        mixel_node_add_child(&b->container_node, &b->label_node);
        mixel_node_add_child(&b->container_node, &b->icon_node);
        mixel_node_add_child(&root, &b->container_node);
    }

    mixel_ui_update_focus_list(&root);

    struct drv2605_rom_data click_seq = haptics_effect_single(9);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);
    struct drv2605_rom_data back_seq = haptics_effect_single(88);
    const struct input_hal_device *input = input_handle();

    read_usage(&usage_percent, usage_text, sizeof(usage_text));

    for (;;) {
        lcd_clear(0);
        mixel_render_tree(&root, 0, 0);
        lcd_update();

        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK,
                                          true, K_FOREVER);

        if (triggered & EVT_BTN_UP) {
            mixel_ui_nav_prev();
            haptics_play(&click_seq);
        }

        if (triggered & EVT_BTN_DOWN) {
            mixel_ui_nav_next();
            haptics_play(&click_seq);
        }

        if (triggered & EVT_BTN_BACK) {
            haptics_play(&back_seq);
            input_wait(&input->back, false, 1000);
            break;
        }

        if (triggered & EVT_BTN_SELECT) {
            haptics_play(&success_seq);
            input_wait(&input->select, false, 1000);

            mixel_node_t *focused = mixel_ui_get_focused();
            for (int i = 0; i < BTN_COUNT; i++) {
                if (focused != &buttons[i].container_node) {
                    continue;
                }

                if (confirm_erase(buttons[i].action_id)) {
                    erase_selected(buttons[i].action_id);
                    read_usage(&usage_percent, usage_text, sizeof(usage_text));
                }
                break;
            }

            /* The confirm menu rebuilt the focus list, so restore ours */
            mixel_ui_update_focus_list(&root);
        }
    }

    return 0;
}

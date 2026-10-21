#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/logging/log.h>

#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "pmic/pmic_hal.h"
#include "tick_engine/tick_engine.h"
#include "apps/app_registry.h"
#include "settings/settings.h"
#include "settings/config_store.h"

#include "global_events.h"
#include "home_menu.h"
#include "storage_helpers.h"

LOG_MODULE_REGISTER(home_menu, LOG_LEVEL_INF);

#define MAX_ENTRIES 32

enum {
    HOME_FACES = 1,
    HOME_APPS
};

static layouts_menu_item_t home_menu_items[] = {
    {.text = "Faces",        .icon = ICON_CLOCK,      .action_id = HOME_FACES                             },
    {.text = "Apps",         .icon = ICON_GRID_MIXED, .action_id = HOME_APPS                              },
    {.text = "Settings",     .icon = ICON_SETTINGS,   .action_ptr = settings,       .has_action_ptr = true},
};

/*
 * Items for whichever list menu is open, the apps menu or the face selector. They are never open at
 * the same time and every entry is written in full before a menu opens, so they share the buffer.
 */
static layouts_menu_item_t menu_items[MAX_ENTRIES];

int select_tick_or_internal(char *name, unsigned char icon, const char *dir_path, bool builtin_apps)
{
    layouts_menu_item_t *items = menu_items;
    static char paths[MAX_ENTRIES][270];
    static char names[MAX_ENTRIES][32];
    static uint8_t icons[MAX_ENTRIES][18];

    int count = 0;

    if (builtin_apps) {
        STRUCT_SECTION_FOREACH(app_entry, app) {
            if (count >= MAX_ENTRIES) {
                break;
            }
            items[count++] = (layouts_menu_item_t){
                .text = app->name,
                .icon = app->icon,
                .action_ptr = app->run,
                .has_action_ptr = true,
            };
        }
    }
    int first_file = count;

    struct fs_dir_t dir;
    struct fs_dirent entry;
    fs_dir_t_init(&dir);

    if (fs_opendir(&dir, dir_path) == 0) {
        while (count < MAX_ENTRIES && fs_readdir(&dir, &entry) == 0 && entry.name[0]) {
            char *ext = strrchr(entry.name, '.');
            bin_header_t meta;

            if (entry.type != FS_DIR_ENTRY_FILE || !ext || strcmp(ext, ".mbin") != 0) {
                continue;
            }

            snprintf(paths[count], sizeof(paths[count]), "%s/%s", dir_path, entry.name);
            if (!tick_load_metadata(paths[count], &meta)) {
                continue;
            }

            strncpy(names[count], meta.name, sizeof(names[count]) - 1);
            names[count][sizeof(names[count]) - 1] = '\0';
            memcpy(icons[count], meta.icon, sizeof(icons[count]));

            items[count] = (layouts_menu_item_t){
                .text = names[count],
                .has_bitmap = true,
                .bitmap = icons[count],
                .action_id = count,
            };
            count++;
        }
        fs_closedir(&dir);
    }

    if (count == 0) {
        return -1;
    }

    int selection = layouts_menu_scroll(name, icon, &Org_01, items, count);

    if (selection >= first_file && selection < count) {
        tick_launch(paths[selection]);
        return 0;
    }

    return selection;
}

#define FACES_DIR       "/ext_storage/faces"
#define APPS_DIR        "/ext_storage/apps"
#define CONFIG_KEY_FACE "face/active"
#define MAX_FACES      16
#define FACE_FILE_MAX  32

static char face_files[MAX_FACES][FACE_FILE_MAX];
static char face_names[MAX_FACES][16];
static uint8_t face_icons[MAX_FACES][18];
static int face_count;
static char active_file[FACE_FILE_MAX];

static void face_path(char *path, size_t len, const char *file)
{
    snprintf(path, len, FACES_DIR "/%s", file);
}

static void scan_faces(void)
{
    struct fs_dir_t dir;
    struct fs_dirent entry;

    face_count = 0;
    fs_dir_t_init(&dir);

    if (fs_opendir(&dir, FACES_DIR) != 0) {
        return;
    }

    while (face_count < MAX_FACES && fs_readdir(&dir, &entry) == 0 && entry.name[0]) {
        char *ext = strrchr(entry.name, '.');
        char path[FACE_FILE_MAX + sizeof(FACES_DIR) + 1];
        bin_header_t meta;

        if (entry.type != FS_DIR_ENTRY_FILE || !ext || strcmp(ext, ".mbin") != 0
            || strlen(entry.name) >= FACE_FILE_MAX) {
            continue;
        }

        face_path(path, sizeof(path), entry.name);
        if (!tick_load_metadata(path, &meta)) {
            continue;
        }

        strcpy(face_files[face_count], entry.name);
        strncpy(face_names[face_count], meta.name, sizeof(face_names[0]) - 1);
        face_names[face_count][sizeof(face_names[0]) - 1] = '\0';
        memcpy(face_icons[face_count], meta.icon, sizeof(face_icons[0]));
        face_count++;
    }

    fs_closedir(&dir);
}

static void load_active_face(void)
{
    char path[FACE_FILE_MAX + sizeof(FACES_DIR) + 1];

    active_file[0] = '\0';

    if (config_store_get_str(config_store_handle(), CONFIG_KEY_FACE, active_file,
                             sizeof(active_file)) > 0) {
        face_path(path, sizeof(path), active_file);
        if (tick_face_load(path)) {
            return;
        }
        LOG_WRN("saved face %s did not load", active_file);
        active_file[0] = '\0';
    }

    scan_faces();
    for (int i = 0; i < face_count; i++) {
        face_path(path, sizeof(path), face_files[i]);
        if (tick_face_load(path)) {
            strcpy(active_file, face_files[i]);
            return;
        }
    }

    LOG_WRN("no watch face available");
}

static void draw_centered(int y, const char *text)
{
    int x1, y1, w, h;

    lcd_get_font_bounds_lc(text, &Org_01, 0, 0, 1, &x1, &y1, &w, &h);
    lcd_draw_font_lc((DISP_WIDTH - w) / 2, y, text, &Org_01, 1, 1);
}

static void render_no_face(void)
{
    lcd_clear(0);
    draw_centered(52, "No watch face");
    draw_centered(68, "Press SELECT");
    draw_centered(78, "for the menu");
    lcd_update();
}

static void render_face(void)
{
    if (!active_file[0]) {
        render_no_face();
        return;
    }

    int ret = tick_face_render();
    if (ret != 0) {
        LOG_WRN("face frame failed (%d)", ret);
    }
}

static bool select_face(void)
{
    layouts_menu_item_t *items = menu_items;
    struct drv2605_rom_data back_seq = haptics_effect_single(88);

    scan_faces();
    if (face_count == 0) {
        haptics_play(&back_seq);
        return false;
    }

    /* a normal menu: each face with the icon from its file */
    for (int i = 0; i < face_count; i++) {
        items[i] = (layouts_menu_item_t){
            .text = face_names[i],
            .has_bitmap = true,
            .bitmap = face_icons[i],
            .action_id = i,
        };
    }

    int selection = layouts_menu_scroll("Faces", ICON_CLOCK, &Org_01, items, face_count);
    if (selection < 0 || selection >= face_count) {
        return false;
    }

    /* the one that is already running does not need loading again */
    if (strcmp(face_files[selection], active_file) == 0) {
        return true;
    }

    char path[FACE_FILE_MAX + sizeof(FACES_DIR) + 1];
    face_path(path, sizeof(path), face_files[selection]);

    if (!tick_face_load(path)) {
        haptics_play(&back_seq);
        load_active_face(); /* the failed load emptied the VM, get a face back */
        return false;
    }

    strcpy(active_file, face_files[selection]);
    int ret = config_store_set_str(config_store_handle(), CONFIG_KEY_FACE, active_file);
    if (ret < 0) {
        LOG_WRN("could not save the active face (%d)", ret);
    }
    return true;
}

/* four bars of battery for the top bar icon, a bolt while charging */
static unsigned char battery_icon(void)
{
    struct pmic_charge_status charge;
    struct pmic_battery_status battery;

    if (pmic_get_charge_status(&charge) == 0 && charge.charging) {
        return ICON_BATTERY_CHARGE;
    }

    if (pmic_get_battery_status(&battery) != 0 || battery.voltage_mv == 0) {
        return ICON_BATTERY_WARNING; /* no reading */
    }

    if (battery.percent > 65) {
        return ICON_BATTERY_3;
    } else if (battery.percent > 35) {
        return ICON_BATTERY_2;
    } else if (battery.percent > 10) {
        return ICON_BATTERY_1;
    }
    return ICON_BATTERY_0;
}

/* Runs until the user backs out or picks a face, both end up on the watch face. */
static void main_menu(void)
{
    for (;;) {
        int selection = layouts_menu_scroll("Home", battery_icon(), &Org_01, home_menu_items,
                                            ARRAY_SIZE(home_menu_items));

        if (selection == HOME_FACES) {
            if (select_face()) {
                return;
            }
        } else if (selection == HOME_APPS) {
            while (select_tick_or_internal("Apps", ICON_GRID_MIXED, APPS_DIR, true) != -1) {
            }
        } else if (selection == -1) {
            return;
        }
    }
}

#define BUTTON_EVENTS (EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK)

/*
 * The center of the OS. The watch face is the home screen: it draws a frame when the RTC's minute
 * tick arrives and when the menu is closed, and in between the CPU sleeps here waiting for either
 * that tick or SELECT, which opens the menu. Does not return.
 */
int home_menu()
{
    check_create_dir(FACES_DIR);
    check_create_dir(APPS_DIR);

    load_active_face();
    render_face();

    for (;;) {
        /* wait_safe takes only these events, so the minute tick still reaches the other waiters */
        uint32_t events = k_event_wait_safe(&global_events, EVT_RTC_MINUTE | EVT_BTN_SELECT, false,
                                            K_FOREVER);

        if (events & EVT_BTN_SELECT) {
            const struct input_hal_device *input = input_handle();

            input_wait(&input->select, false, 1000);
            main_menu();

            /*
             * The menus wait for buttons without consuming them, so presses made in there are
             * still pending. Drop them (and the minute tick, the frame below is current) or they
             * would open the menu again at once.
             */
            k_event_clear(&global_events, BUTTON_EVENTS | EVT_RTC_MINUTE);
        }

        render_face();
    }
}

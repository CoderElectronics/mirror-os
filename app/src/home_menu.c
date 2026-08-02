#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>

#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "tick_engine/tick_engine.h"

#include "apps/demo_haptics.h"
#include "apps/demo_hibernate.h"
#include "apps/app_settings.h"
#include "apps/app_stopwatch.h"

LOG_MODULE_REGISTER(home_menu, LOG_LEVEL_INF);

/* app/binary selection menu */
int select_tick_or_internal(char *name, unsigned char icon, const char *dir_path, layouts_menu_item_t *template, int template_count) {
    struct fs_dir_t dir;
    struct fs_dirent entry;
    fs_dir_t_init(&dir);

    if (fs_opendir(&dir, dir_path) != 0) {
        return 0;
    }

    layouts_menu_item_t *items = NULL;
    char **paths = NULL;
    int min_select = 0;
    int count = 0;

    if (template && template_count > 0) {
        min_select = template_count;
        count = template_count;

        items = malloc(count * sizeof(layouts_menu_item_t));
        paths = malloc(count * sizeof(char *));

        for (int i = 0; i < count; i++) {
            items[i] = template[i];
            paths[i] = NULL;
        }
    }

    while (fs_readdir(&dir, &entry) == 0 && entry.name[0] != '\0') {
        char *ext = strrchr(entry.name, '.');

        if (entry.type != FS_DIR_ENTRY_FILE || !ext || strcmp(ext, ".mbin") != 0) {
            continue;
        }

        char filepath[270];
        snprintf(filepath, sizeof(filepath), "%s/%s", dir_path, entry.name);

        bin_header_t meta;
        if (tick_load_metadata(filepath, &meta)) {
            items = realloc(items, (count + 1) * sizeof(layouts_menu_item_t));
            paths = realloc(paths, (count + 1) * sizeof(char *));

            paths[count] = malloc(strlen(filepath) + 1);
            strcpy(paths[count], filepath);

            char *name_str = malloc(strlen(meta.name) + 1);
            strcpy(name_str, meta.name);

            uint8_t *icon_bmp = malloc(18);
            memcpy(icon_bmp, meta.icon, 18);

            items[count].text = name_str;

            items[count].has_bitmap = true;
            items[count].bitmap = icon_bmp;

            items[count].has_action_ptr = false;
            items[count].action_id = count;

            count++;
        }
    }

    fs_closedir(&dir);

    int ret_val = 0;

    if (count > 0) {
        int selection = layouts_menu_scroll(name, icon, &Org_01, items, count);

        if (selection >= min_select) {
            tick_launch(paths[selection]);
        } else {
            ret_val = selection;
        }
    }

    for (int i = min_select; i < count; i++) {
        free((void *)items[i].text);
        free((void *)items[i].bitmap);
        free(paths[i]);
    }

    if (items) {
        free(items);
    }

    if (paths) {
        free(paths);
    }

    return ret_val;
}

/* Internal apps */
static layouts_menu_item_t home_apps_items_template[] = {
    {.text = "Haptic Demo",  .icon = ICON_VIBRATE,    .action_ptr = demo_haptics,        .has_action_ptr = true},
    {.text = "Hibernate",    .icon = ICON_TESTTUBE,   .action_ptr = demo_hibernate,      .has_action_ptr = true},
    {.text = "Stopwatch",    .icon = ICON_CLOCK,      .action_ptr = app_stopwatch,       .has_action_ptr = true},
};

/* Root home menu */
enum {
    HOME_FACES = 1,
    HOME_APPS
};

static layouts_menu_item_t home_menu_items[] = {
    {.text = "Faces",        .icon = ICON_CLOCK,      .action_id = HOME_FACES                             },
    {.text = "Apps",         .icon = ICON_GRID_MIXED, .action_id = HOME_APPS                              },
    {.text = "Settings",     .icon = ICON_SETTINGS,   .action_ptr = app_settings,   .has_action_ptr = true},
};

int home_menu() {
    for (;;) {
        bool run = true;

        while (run) {
            int selection = layouts_menu_scroll(
                "Home",
                ICON_BATTERY_3,
                &Org_01,
                home_menu_items,
                sizeof(home_menu_items) / sizeof(home_menu_items[0])
            );

            switch(selection) {
                case -1:
                    run = false;
                    break;
                case 0:
                    break;
                case HOME_FACES:
                    while (run) {
                        int res = select_tick_or_internal(
                            "Faces",
                            ICON_CLOCK,
                            "/storage/faces",
                            NULL,
                            0
                        );

                        if (res == -1) {
                            run = false;
                        }
                    }
                    run = true;
                    break;
                case HOME_APPS:
                    while (run) {
                        int res = select_tick_or_internal(
                                "Apps",
                                ICON_GRID_MIXED,
                                "/storage/apps",
                                home_apps_items_template,
                                sizeof(home_apps_items_template) / sizeof(home_apps_items_template[0])
                            );

                        if (res == -1) {
                            run = false;
                        }
                    }
                    run = true;
                    break;
            }
        }
    }
}

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>

#include "lcd/layouts.h"
#include "lcd/mixel.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "tick_engine/tick_engine.h"
#include "apps/app_registry.h"
#include "settings/settings.h"

#include "home_menu.h"
#include "storage_helpers.h"

/* size of the menu's buffers, shared between the built-in apps and the .mbin files on storage */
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
 * Menu of the registered built-in apps (if builtin_apps) followed by any .mbin files in dir_path.
 * Returns -1 if the user backs out or there is nothing to show.
 */
int select_tick_or_internal(char *name, unsigned char icon, const char *dir_path, bool builtin_apps)
{
    static layouts_menu_item_t items[MAX_ENTRIES];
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

int home_menu()
{
    check_create_dir("/ext_storage/faces");
    check_create_dir("/ext_storage/apps");

    for (;;) {
        int selection = layouts_menu_scroll("Home", ICON_BATTERY_3, &Org_01,
                                            home_menu_items, ARRAY_SIZE(home_menu_items));

        if (selection == HOME_FACES) {
            while (select_tick_or_internal("Faces", ICON_CLOCK, "/ext_storage/faces", false) != -1) {
            }
        } else if (selection == HOME_APPS) {
            while (select_tick_or_internal("Apps", ICON_GRID_MIXED, "/ext_storage/apps", true) != -1) {
            }
        }
    }
}

#pragma once

/*
 * Apps register themselves at build time, the Apps menu is built from whatever is registered.
 * Adding an app is one APP_REGISTER() line in the app's own source file:
 *
 *     APP_REGISTER(stopwatch, "Stopwatch", ICON_CLOCK, app_stopwatch);
 *
 * `id` must be a unique C identifier, `run` is the app's entry point: it runs until the user
 * leaves the app and returns 0. There is no limit on how many apps can register.
 *
 * Apps are listed alphabetically by id, the linker sorts them (SORT_BY_NAME). To change the
 * order, change the id.
 *
 * Iterate with STRUCT_SECTION_FOREACH(app_entry, app) { ... }, the number of apps is available
 * from STRUCT_SECTION_COUNT(app_entry, &count).
 */

#include <zephyr/sys/iterable_sections.h>

struct app_entry {
    const char *name;
    unsigned char icon;
    int (*run)(void);
};

#define APP_REGISTER(id, app_name, app_icon, run_fn)                 \
    STRUCT_SECTION_ITERABLE(app_entry, app_entry_##id) = {           \
        .name = (app_name),                                          \
        .icon = (app_icon),                                          \
        .run = (run_fn),                                             \
    }

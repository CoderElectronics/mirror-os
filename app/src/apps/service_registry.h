#pragma once

/*
 * Software services register themselves at build time and are all started by one services_init()
 * call. This is for services only: hardware bring-up (display, input, haptics, RTC, PMIC,
 * sensors) stays explicit in main() so its order and failure handling are easy to see.
 *
 *     SERVICE_REGISTER(activity, "activity", activity_service_init);
 *
 * Services must not depend on each other: they start in link order (alphabetical by id), which
 * is stable but not something to rely on. A service that fails to init is logged and skipped,
 * boot continues.
 */

#include <zephyr/sys/iterable_sections.h>

struct service_entry {
    const char *name;
    int (*init)(void);
};

#define SERVICE_REGISTER(id, service_name, init_fn)          \
    STRUCT_SECTION_ITERABLE(service_entry, service_entry_##id) = { \
        .name = (service_name),                              \
        .init = (init_fn),                                   \
    }

/* Starts every registered service. Call after the hardware is up. */
void services_init(void);

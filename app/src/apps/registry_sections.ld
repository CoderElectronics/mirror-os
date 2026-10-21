#include <zephyr/linker/iterable_sections.h>

/* collect every app_entry and service_entry struct into RAM, 4-byte aligned */
ITERABLE_SECTION_RAM(app_entry, 4)
ITERABLE_SECTION_RAM(service_entry, 4)

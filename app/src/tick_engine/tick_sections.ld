#include <zephyr/linker/iterable_sections.h>

/* tells the linker to collect all 'ffi_registration' structs into RAM and 4-byte align them */
ITERABLE_SECTION_RAM(ffi_registration, 4)

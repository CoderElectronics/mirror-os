# heatshrink, fetched by west (west.yml, modules/lib/heatshrink), only built with CONFIG_HEATSHRINK.
# It has no zephyr/module.yml, so it is built from here rather than as a Zephyr module.

if(DEFINED WEST_TOPDIR)
  set(HEATSHRINK_DIR ${WEST_TOPDIR}/modules/lib/heatshrink)
else()
  set(HEATSHRINK_DIR ${ZEPHYR_BASE}/../modules/lib/heatshrink)
endif()

if(NOT EXISTS ${HEATSHRINK_DIR}/heatshrink_decoder.c)
  message(FATAL_ERROR "heatshrink not found in ${HEATSHRINK_DIR}, run: west update heatshrink")
endif()

zephyr_library_named(heatshrink)
zephyr_library_sources(${HEATSHRINK_DIR}/heatshrink_decoder.c)
zephyr_library_sources_ifdef(CONFIG_HEATSHRINK_ENCODER ${HEATSHRINK_DIR}/heatshrink_encoder.c)

# users include "heatshrink_decoder.h" / "heatshrink_encoder.h"
zephyr_include_directories(${HEATSHRINK_DIR})

# Kconfig-driven config in place of the library's hard-coded one, for every file (see the header)
zephyr_compile_options(-include ${CMAKE_CURRENT_SOURCE_DIR}/heatshrink_zephyr_config.h)

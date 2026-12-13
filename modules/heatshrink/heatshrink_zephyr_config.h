/*
 * heatshrink configuration from Kconfig (modules/heatshrink/Kconfig).
 *
 * Force-included into every source file while CONFIG_HEATSHRINK is set (see CMakeLists.txt next to this file).
 * It takes heatshrink's include guard, so the library's own heatshrink_config.h, which hard-codes
 * these values, is skipped everywhere. That keeps the library and the code using it agreeing on
 * the size of the encoder/decoder structs.
 */
#pragma once

#define HEATSHRINK_CONFIG_H

#ifdef CONFIG_HEATSHRINK_DYNAMIC_ALLOC
#include <stdlib.h>
#define HEATSHRINK_DYNAMIC_ALLOC 1
#define HEATSHRINK_MALLOC(SZ) malloc(SZ)
#define HEATSHRINK_FREE(P, SZ) free(P)
#else
#define HEATSHRINK_DYNAMIC_ALLOC 0
#define HEATSHRINK_STATIC_INPUT_BUFFER_SIZE CONFIG_HEATSHRINK_INPUT_BUFFER_SIZE
#define HEATSHRINK_STATIC_WINDOW_BITS CONFIG_HEATSHRINK_WINDOW_BITS
#define HEATSHRINK_STATIC_LOOKAHEAD_BITS CONFIG_HEATSHRINK_LOOKAHEAD_BITS
#if CONFIG_HEATSHRINK_LOOKAHEAD_BITS >= CONFIG_HEATSHRINK_WINDOW_BITS
#error "CONFIG_HEATSHRINK_LOOKAHEAD_BITS must be smaller than CONFIG_HEATSHRINK_WINDOW_BITS"
#endif
#endif

#define HEATSHRINK_DEBUGGING_LOGS 0

#ifdef CONFIG_HEATSHRINK_USE_INDEX
#define HEATSHRINK_USE_INDEX 1
#else
#define HEATSHRINK_USE_INDEX 0
#endif

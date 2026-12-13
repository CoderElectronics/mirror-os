#pragma once

#include <stdbool.h>
#include <stdint.h>

/* total length of the boot animation, the last frame is the finished logo */
#define BOOT_ANIM_DURATION_MS 5900

/*
 * Draws the boot animation frame for time t_ms (0 .. BOOT_ANIM_DURATION_MS) into the framebuffer.
 * Stateless: every frame is drawn from scratch, so any frame rate works and frames can be skipped.
 * The caller pushes the frame with lcd_update().
 *
 * show_text adds the "mirror OS" wordmark under the logo; without it the logo is centered.
 */
void boot_anim_draw(uint32_t t_ms, bool show_text);

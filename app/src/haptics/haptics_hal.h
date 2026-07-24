#ifndef HAPTICS_HAL_H
#define HAPTICS_HAL_H

#include <zephyr/device.h>
#include <zephyr/drivers/haptics/drv2605.h>

const struct device *haptics_init(void);
const struct device *haptics_handle(void);

int haptics_play(const struct drv2605_rom_data *effect);
struct drv2605_rom_data haptics_effect_single(uint8_t num);

/*
 * TI effects note:
 *
 * Max effect index is 124, there are a lot of similar ones but these are interesting.
 * 53, 54 - gentle quad rumble for notification
 * 58 - rumble with sharp ending
 * 75, 83 - ramping rumble
 * 88, 90, 112, 114 - rumble with tap
 *
 * 45 - double tap
 * 24 - single tap
 */

#endif

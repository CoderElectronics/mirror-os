#ifndef HAPTICS_H
#define HAPTICS_H

#include <zephyr/device.h>
#include <zephyr/drivers/haptics/drv2605.h>

const struct device *haptics_init(void);
const struct device *haptics_handle(void);

int haptics_play(const struct drv2605_rom_data *effect);

extern const struct drv2605_rom_data haptics_seq_click;
extern const struct drv2605_rom_data haptics_seq_escalate;

#endif

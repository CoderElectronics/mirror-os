#ifndef INPUT_HAL_H
#define INPUT_HAL_H

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

struct input_hal_device {
    struct gpio_dt_spec up;
    struct gpio_dt_spec down;
    struct gpio_dt_spec select;
    struct gpio_dt_spec back;
};

const struct input_hal_device *input_init(void);
const struct input_hal_device *input_handle(void);
bool input_get(const struct gpio_dt_spec *input_item);
void input_wait(const struct gpio_dt_spec *input_item, bool desired, int64_t timeout);

#endif

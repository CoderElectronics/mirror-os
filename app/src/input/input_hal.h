#pragma once

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

struct input_hal_device {
    struct gpio_dt_spec up;
    struct gpio_dt_spec down;
    struct gpio_dt_spec select;
    struct gpio_dt_spec back;

    struct gpio_callback up_cb_data;
    struct gpio_callback down_cb_data;
    struct gpio_callback select_cb_data;
    struct gpio_callback back_cb_data;
};

const struct input_hal_device *input_init(void);
const struct input_hal_device *input_handle(void);
bool input_get(const struct gpio_dt_spec *input_item);
void input_wait(const struct gpio_dt_spec *input_item, bool desired, int64_t timeout);

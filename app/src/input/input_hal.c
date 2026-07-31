#include "input_hal.h"
#include "zephyr/kernel.h"
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/drivers/gpio.h>

LOG_MODULE_REGISTER(input_hal, LOG_LEVEL_INF);

const struct input_hal_device input_dev = {
    .up = GPIO_DT_SPEC_GET(DT_ALIAS(btnup), gpios),
    .down = GPIO_DT_SPEC_GET(DT_ALIAS(btndown), gpios),
    .select = GPIO_DT_SPEC_GET(DT_ALIAS(btnselect), gpios),
    .back = GPIO_DT_SPEC_GET(DT_ALIAS(btnback), gpios)
};

/**
 * inits the input HAL, returning true if successful since no handle is needed
 *
 * @return true if successful, false otherwise
 */
const struct input_hal_device *input_init(void) {
    // check all pin status first
    if (!gpio_is_ready_dt(&input_dev.up)
     || !gpio_is_ready_dt(&input_dev.down)
     || !gpio_is_ready_dt(&input_dev.select)
     || !gpio_is_ready_dt(&input_dev.back)) {
        LOG_ERR("Input GPIO pins not ready");
        return NULL;
    }

    // configure all pins as needed
    gpio_pin_configure_dt(&input_dev.up, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.down, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.select, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.back, GPIO_INPUT);

    LOG_INF("Input init done");
    return &input_dev;
}

const struct input_hal_device *input_handle(void) {
    return &input_dev;
}

bool input_get(const struct gpio_dt_spec *input_item) {
    if (!gpio_is_ready_dt(input_item)) {
        LOG_INF("Invalid input get");
        return false;
    }

    return gpio_pin_get_dt(input_item) == 1;
}

void input_wait(const struct gpio_dt_spec *input_item, bool desired, int64_t timeout) {
    int64_t time = k_uptime_get();
    bool curr = !desired;

    while (curr != desired) {
        k_msleep(15);
        curr = input_get(input_item);

        if (k_uptime_get() - time > timeout) {
            return;
        }
    }
}

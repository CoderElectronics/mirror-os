#include "input_hal.h"
#include "global_events.h"
#include "zephyr/kernel.h"
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/drivers/gpio.h>

LOG_MODULE_REGISTER(input_hal, LOG_LEVEL_INF);

/* The line must be quiet (no edges) for this long before its level is trusted. */
#define INPUT_DEBOUNCE_MS 20

struct input_hal_device input_dev = {
    .up = GPIO_DT_SPEC_GET(DT_ALIAS(btnup), gpios),
    .down = GPIO_DT_SPEC_GET(DT_ALIAS(btndown), gpios),
    .select = GPIO_DT_SPEC_GET(DT_ALIAS(btnselect), gpios),
    .back = GPIO_DT_SPEC_GET(DT_ALIAS(btnback), gpios)
};

struct debounced_btn {
    const struct gpio_dt_spec *spec;
    struct k_work_delayable work;
    uint32_t evt;
    bool pressed; /* last debounced state */
};

static struct debounced_btn btn_up     = { .spec = &input_dev.up,     .evt = EVT_BTN_UP };
static struct debounced_btn btn_down   = { .spec = &input_dev.down,   .evt = EVT_BTN_DOWN };
static struct debounced_btn btn_select = { .spec = &input_dev.select, .evt = EVT_BTN_SELECT };
static struct debounced_btn btn_back   = { .spec = &input_dev.back,   .evt = EVT_BTN_BACK };

/* Runs in the system workqueue once the line has been quiet for INPUT_DEBOUNCE_MS. */
static void debounce_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct debounced_btn *btn = CONTAINER_OF(dwork, struct debounced_btn, work);

    bool active = gpio_pin_get_dt(btn->spec) == 1;

    if (active && !btn->pressed) {
        btn->pressed = true;
        k_event_post(&global_events, btn->evt);
    } else if (!active) {
        btn->pressed = false;
    }
}

/* Any edge (press or release bounce) restarts the quiet-period timer. */
static void btn_isr(struct debounced_btn *btn) {
    k_work_reschedule(&btn->work, K_MSEC(INPUT_DEBOUNCE_MS));
}

static void up_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins) {
    btn_isr(&btn_up);
}

static void down_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins) {
    btn_isr(&btn_down);
}

static void select_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins) {
    btn_isr(&btn_select);
}

static void back_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins) {
    btn_isr(&btn_back);
}

static void btn_setup(struct debounced_btn *btn, struct gpio_callback *cb, gpio_callback_handler_t isr) {
    k_work_init_delayable(&btn->work, debounce_work_handler);
    btn->pressed = gpio_pin_get_dt(btn->spec) == 1;

    gpio_init_callback(cb, isr, BIT(btn->spec->pin));
    gpio_add_callback(btn->spec->port, cb);
    gpio_pin_interrupt_configure_dt(btn->spec, GPIO_INT_EDGE_BOTH);
}

const struct input_hal_device *input_init(void) {
    if (!gpio_is_ready_dt(&input_dev.up)
     || !gpio_is_ready_dt(&input_dev.down)
     || !gpio_is_ready_dt(&input_dev.select)
     || !gpio_is_ready_dt(&input_dev.back)) {
        LOG_INF("input rdy err");
        return NULL;
    }

    gpio_pin_configure_dt(&input_dev.up, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.down, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.select, GPIO_INPUT);
    gpio_pin_configure_dt(&input_dev.back, GPIO_INPUT);

    btn_setup(&btn_up, &input_dev.up_cb_data, up_isr);
    btn_setup(&btn_down, &input_dev.down_cb_data, down_isr);
    btn_setup(&btn_select, &input_dev.select_cb_data, select_isr);
    btn_setup(&btn_back, &input_dev.back_cb_data, back_isr);

    LOG_INF("input init done");
    return &input_dev;
}

const struct input_hal_device *input_handle(void) {
    return &input_dev;
}

bool input_get(const struct gpio_dt_spec *input_item) {
    if (!gpio_is_ready_dt(input_item)) {
        return false;
    }

    return gpio_pin_get_dt(input_item) == 1;
}

void input_wait(const struct gpio_dt_spec *input_item, bool desired, int64_t timeout) {
    int64_t start = k_uptime_get();
    int64_t stable_since = -1;

    /* Return only once the pin has held `desired` continuously for the debounce period. */
    while (k_uptime_get() - start <= timeout) {
        if (input_get(input_item) == desired) {
            if (stable_since < 0) {
                stable_since = k_uptime_get();
            } else if (k_uptime_get() - stable_since >= INPUT_DEBOUNCE_MS) {
                return;
            }
        } else {
            stable_since = -1;
        }
        k_msleep(5);
    }
}

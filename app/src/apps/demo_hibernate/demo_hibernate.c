#include <zephyr/sys/poweroff.h>
#include <hal/nrf_gpio.h>
#include <lcd/fonts/Mirror_Icons12.h>
#include <apps/app_registry.h>

int demo_hibernate(void) {
    nrf_gpio_cfg_input(17, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_sense_set(17, NRF_GPIO_PIN_SENSE_LOW);

    sys_poweroff();

    return 0;
}

APP_REGISTER(hibernate, "Hibernate", ICON_TESTTUBE, demo_hibernate);

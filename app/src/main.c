#include <stdint.h>
#include <stdbool.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/haptics/drv2605.h>
#include <zephyr/drivers/rtc.h>

#include "global_config.h"

#include "haptics/haptics_hal.h"
#include "input/input_hal.h"
#include "pmic/pmic_hal.h"
#include "ext_rtc/ext_rtc_hal.h"
#include "sensing/baro_hal.h"
#include "sensing/imu_hal.h"
#include "usb/usbmode.h"

#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/fonts/Org_01.h"
#include "lcd/fonts/Mirror_Icons12.h"

#include "home_menu.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/*
USBD_DEVICE_DEFINE(sample_usbd,
                   DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)),
                   0x2FE3, 0x0001);

USBD_CONFIGURATION_DEFINE(sample_config, USB_SCD_SELF_POWERED, 100, NULL);

USBD_DESC_LANG_DEFINE(sample_lang);
USBD_DESC_MANUFACTURER_DEFINE(sample_mfr, "Nordic Semiconductor");
USBD_DESC_PRODUCT_DEFINE(sample_product, "nRF52833 Storage");
*/

/**
 * @brief Configures, initializes, and enables the new USBD stack.
 */
/*int setup_usb_storage(void)
{
    int ret;

    usbd_add_descriptor(&sample_usbd, &sample_lang);
    usbd_add_descriptor(&sample_usbd, &sample_mfr);
    usbd_add_descriptor(&sample_usbd, &sample_product);

    ret = usbd_add_configuration(&sample_usbd, USBD_SPEED_FS, &sample_config);
    if (ret) {
        LOG_ERR("Failed to add configuration: %d", ret);
        return ret;
    }

    ret = usbd_register_all_classes(&sample_usbd, USBD_SPEED_FS, 1, NULL);
    if (ret) {
        LOG_ERR("Failed to register USB classes: %d", ret);
        return ret;
    }

    ret = usbd_init(&sample_usbd);
    if (ret) {
        LOG_ERR("Failed to initialize USB device: %d", ret);
        return ret;
    }

    ret = usbd_enable(&sample_usbd);
    if (ret) {
        LOG_ERR("Failed to enable USB device: %d", ret);
        return ret;
    }

    LOG_INF("USBD stack enabled successfully. Mass Storage should be visible!");

    return 0;
}*/

void my_minute_interrupt_callback(const struct device *dev, void *user_data)
{
    struct rtc_time time;
    int ret;

    /* Fetch the current time from the RV-3028-C7 */
    ret = rtc_get_time(dev, &time);

    if (ret == 0) {
        /*
         * In Zephyr's rtc_time struct:
         * - tm_year is years since 1900
         * - tm_mon is months since January (0-11)
         */
        LOG_INF("RTC Time: %04d-%02d-%02d %02d:%02d:%02d",
                time.tm_year + 1900,
                time.tm_mon + 1,
                time.tm_mday,
                time.tm_hour,
                time.tm_min,
                time.tm_sec);
    } else {
        LOG_ERR("Failed to read RTC time inside callback (err %d)", ret);
    }
}

void configure_rtc_alarm(void) {
    const struct device *rtc_dev = ext_rtc_handle();

    rtc_update_set_callback(rtc_dev, my_minute_interrupt_callback, NULL);
    LOG_INF("1-minute RTC callback registered successfully.");
}

int main(void) {
    const struct device *display_handle = lcd_init();
    if (!display_handle) {
        LOG_ERR("disp init err");
        return -1;
    }

    const struct device *haptics_handle = haptics_init();
    if (!haptics_handle) {
        LOG_ERR("haptics init err");
        return -1;
    }

    const struct input_hal_device *input_handle = input_init();
    if (!input_handle) {
        LOG_ERR("input init err");
        return -1;
    }

    const struct device *ext_rtc_handle = ext_rtc_init();
    if (!ext_rtc_handle) {
        LOG_ERR("ext rtc init err");
        return -1;
    }

    home_menu();

    return 0;
}

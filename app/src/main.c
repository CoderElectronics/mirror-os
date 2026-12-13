#include <stdint.h>
#include <stdbool.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/haptics/drv2605.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/usb/usb_device.h>

#include "haptics/haptics_hal.h"
#include "input/input_hal.h"
#include "pmic/pmic_hal.h"
#include "ext_rtc/ext_rtc_hal.h"
#include "sensing/sensing_hal.h"
#include "settings/config_store.h"
#include "apps/service_registry.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/boot_anim.h"
#include "lcd/fonts/Org_01.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "usb/mgmt_handlers.h"

#include "global_config.h"
#include "global_events.h"
#include "home_menu.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define BOOT_ANIM_SHOW_TEXT true
#define BOOT_ANIM_FRAME_MS  33   /* about what the panel manages over 1 MHz SPI */
#define BOOT_ANIM_HOLD_MS   1500 /* finished logo stays up this long */

/* plays the boot animation in real time (a slow frame is skipped, not stretched), then holds it */
static void play_boot_anim(void) {
    int64_t start = k_uptime_get();
    uint32_t t = 0;

    for (;;) {
        boot_anim_draw(t, BOOT_ANIM_SHOW_TEXT);
        lcd_update();
        if (t >= BOOT_ANIM_DURATION_MS) {
            break;
        }

        int64_t next = start + (t / BOOT_ANIM_FRAME_MS + 1) * BOOT_ANIM_FRAME_MS;
        int64_t wait = next - k_uptime_get();
        if (wait > 0) {
            k_msleep((int32_t)wait);
        }
        t = MIN((uint32_t)(k_uptime_get() - start), BOOT_ANIM_DURATION_MS);
    }

    k_msleep(BOOT_ANIM_HOLD_MS);

    /* watch faces only draw their own area, start them from a blank screen */
    lcd_clear(0);
    lcd_update();

    /* presses during the animation would otherwise open the menu straight away */
    k_event_clear(&global_events, EVT_BTN_UP | EVT_BTN_DOWN | EVT_BTN_SELECT | EVT_BTN_BACK);
}

int main(void) {
    const struct pmic_hal_device *pmic_handle = pmic_init();
    if (!pmic_handle) {
        LOG_ERR("pmic init err");
        return -1;
    }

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
        //return -1; // ARI NOTE REMOVE
    }

    if (!sensing_init()) {
        LOG_ERR("sensing init err");
    }

    if (!config_store_init()) {
        LOG_ERR("config store init err");
    }

    if (usb_enable(NULL) != 0) {
        LOG_ERR("usb err");
        return -1;
    }

    mgmt_handlers_init();

    play_boot_anim();

    /* hardware is up, start the registered software services */
    services_init();
    home_menu();

    return 0;
}

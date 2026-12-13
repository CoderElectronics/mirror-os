#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/reboot.h>
#include "settings_power.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "pmic/pmic_hal.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "global_events.h"

LOG_MODULE_REGISTER(settings_power, LOG_LEVEL_INF);

/* how long DOWN has to be held for power save, and BACK to reboot into the bootloader */
#define POWER_SAVE_HOLD_MS 2000
#define FW_UPDATE_HOLD_MS  3000

/* haptic tick while DOWN is held, so it is clear something is about to happen */
#define HOLD_TICK_MS 250

static void render(mixel_node_t *root) {
    lcd_clear(0);
    mixel_render_tree(root, 0, 0);
    lcd_update();
}

/* true once `btn` has been held for hold_ms, false if it was let go before that */
static bool held_for(const struct gpio_dt_spec *btn, int hold_ms) {
    struct drv2605_rom_data tick_seq = haptics_effect_single(9);
    int64_t start = k_uptime_get();
    int64_t next_tick = start;

    while (input_get(btn)) {
        int64_t now = k_uptime_get();
        if (now - start >= hold_ms) {
            return true;
        }
        if (now >= next_tick) {
            haptics_play(&tick_seq);
            next_tick = now + HOLD_TICK_MS;
        }
        k_msleep(20);
    }
    return false;
}

/* line under "Hold DOWN: power save", replaced by the reason when power save does not start */
#define POWER_SAVE_NOTE_LINE 3

/*
 * Power save (ship mode): the nPM1100 cuts power to everything and only USB power brings the
 * watch back. Returns only if it did not start, with the reason in the page's note line.
 */
static void power_save(const char **body) {
    static const char *const off_body[] = {
        "Connect USB",
        "to turn it on.",
    };
    struct pmic_charge_status charge;

    /* with USB connected the nPM1100 would power straight back up, say so before blanking */
    if (pmic_get_charge_status(&charge) == 0 && charge.vbus_present) {
        body[POWER_SAVE_NOTE_LINE] = "UNPLUG USB FIRST";
        return;
    }

    mixel_node_t off_node;
    layouts_notice_t off_notice = {
        .title = "Off",
        .body = off_body,
        .body_count = ARRAY_SIZE(off_body),
    };
    mixel_node_init(&off_node, 0, 8, 128, 112, false, false, layouts_render_notice);
    off_node.user_data = &off_notice;
    render(&off_node);

    /* does not return when it works, the watch is off */
    int ret = pmic_enter_ship_mode();
    LOG_ERR("ship mode did not start (%d)", ret);
    body[POWER_SAVE_NOTE_LINE] = ret == -EBUSY ? "UNPLUG USB FIRST" : "POWER SAVE FAILED";
}

/*
 * Power actions page. SELECT reboots, holding DOWN goes into power save (ship mode), holding BACK
 * reboots into the bootloader for a firmware update over USB, a short BACK press leaves.
 */
int settings_power(void) {
    /* not const: the note under power save is swapped for an error when it does not start */
    const char *body[] = {
        "SELECT: reboot",
        "",
        "Hold DOWN: power save",
        "Plug USB in to disable",
        "",
        "Hold BACK: FW update",
        "Let go once it reboots",
    };
    mixel_node_t root_node, top_bar_node, content_node;
    layouts_top_bar_data_t top_bar_data = { "Power Actions", ICON_LIGHTNING };
    layouts_notice_t notice = {
        .title = "Power",
        .body = body,
        .body_count = ARRAY_SIZE(body),
    };

    mixel_node_init(&root_node, 0, 0, 128, 128, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_node_init(&content_node, 0, 16, 128, 112, false, false, layouts_render_notice);
    content_node.user_data = &notice;
    mixel_node_add_child(&root_node, &content_node);

    const struct input_hal_device *input = input_handle();
    struct drv2605_rom_data back_seq = haptics_effect_single(88);
    struct drv2605_rom_data success_seq = haptics_effect_single(24);

    bool render_frame = false;

    while (1) {
        k_timeout_t wait_time = !render_frame ? K_NO_WAIT : K_FOREVER;

        uint32_t triggered = k_event_wait(&global_events,
                                          EVT_BTN_BACK | EVT_BTN_SELECT | EVT_BTN_DOWN,
                                          true,
                                          wait_time);

        if (triggered & EVT_BTN_BACK) {
            /* firmware update: unchanged from the old FW Update page. Held long enough, it reboots
             * with BACK still down, which makes MCUboot start serial recovery over USB. */
            int time_orig = k_uptime_get();
            bool temp = true;

            while (temp) {
                if (k_uptime_get() - time_orig > FW_UPDATE_HOLD_MS) {
                    sys_reboot(SYS_REBOOT_COLD);
                } else {
                    haptics_play(&back_seq);
                }

                temp = input_get(&input->back);
            }

            break;
        }

        if (triggered & EVT_BTN_SELECT) {
            haptics_play(&success_seq);
            k_msleep(150); /* let the click play out */
            sys_reboot(SYS_REBOOT_COLD);
        }

        if ((triggered & EVT_BTN_DOWN) && held_for(&input->down, POWER_SAVE_HOLD_MS)) {
            haptics_play(&success_seq);
            power_save(body);
            haptics_play(&back_seq); /* only reached when it failed */
        }

        render(&root_node);
        render_frame = true;

        k_msleep(15);
    }

    return 0;
}

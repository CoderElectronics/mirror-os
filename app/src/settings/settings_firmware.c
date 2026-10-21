#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include "settings_firmware.h"
#include "lcd/mixel.h"
#include "lcd/layouts.h"
#include "lcd/lcd_hal.h"
#include "lcd/lcd_prim.h"
#include "input/input_hal.h"
#include "haptics/haptics_hal.h"
#include "lcd/fonts/Mirror_Icons12.h"
#include "lcd/fonts/Org_01.h"
#include "global_events.h"

int settings_firmware(void) {
    static const char *const body[] = {
        "Release after vibration",
        "stops and screen clears.",
    };
    mixel_node_t root_node, top_bar_node, content_node;
    layouts_top_bar_data_t top_bar_data = { "FW Update", ICON_SMARTPHONE };
    layouts_notice_t notice = {
        .title = "Hold BACK",
        .body = body,
        .body_count = ARRAY_SIZE(body),
        .footer = { "Connect to USB", NULL },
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
    struct drv2605_rom_data working_seq = haptics_effect_single(12);

    bool render_frame = false;

    while (1) {
        k_timeout_t wait_time = !render_frame ? K_NO_WAIT : K_FOREVER;

        uint32_t triggered = k_event_wait(&global_events,
                                                EVT_BTN_BACK,
                                                true,
                                                wait_time);

        if (triggered & EVT_BTN_BACK) {
            int time_orig = k_uptime_get();
            bool temp = true;

            while (temp) {
                if (k_uptime_get() - time_orig > 3000) {
                    sys_reboot(SYS_REBOOT_COLD);
                } else {
                    haptics_play(&back_seq);
                }

                temp = input_get(&input->back);
            }

            break;
        }

        lcd_clear(0);
        mixel_render_tree(&root_node, 0, 0);
        lcd_update();
        render_frame = true;

        k_msleep(15);
    }

    return 0;
}

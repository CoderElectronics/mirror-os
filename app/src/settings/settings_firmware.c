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

/**
 * Custom mixel render function for the companion mode page content.
 */
static void render_fw_page(mixel_node_t *node, int abs_x, int abs_y) {
    if (!node) return;

    // --- "Hold BACK" Text & Rounded Box ---
    int usb_x1, usb_y1, usb_w, usb_h;

    // Calculate bounds for "Hold BACK" at 2x scale
    lcd_get_font_bounds_lc("Hold BACK", &Org_01, 0, 0, 2, &usb_x1, &usb_y1, &usb_w, &usb_h);

    // Center horizontally and set a fixed baseline Y coordinate
    // Shifted up by 10px (was abs_y + 45)
    int usb_centered_x = abs_x + ((128 - usb_w) / 2);
    int usb_baseline_y = abs_y + 35;

    // Calculate rounded rectangle coordinates with 8px of padding on all sides
    int padding = 8;
    int rect_x = usb_centered_x + usb_x1 - padding;
    int rect_y = usb_baseline_y + usb_y1 - padding;
    int rect_w = usb_w + (padding * 2);
    int rect_h = usb_h + (padding * 2);

    // Draw the rounded rectangle using the calculated bounds and a corner radius of 8
    lcd_draw_round_rect(rect_x, rect_y - 10, rect_w, rect_h, 8, 1);

    // Draw the "Hold BACK" text inside the box
    lcd_draw_font_lc(usb_centered_x, usb_baseline_y - 10, "Hold BACK", &Org_01, 1, 2);


    // --- Multi-line Instructions Text ---

    // Line 1
    int t1_x1, t1_y1, t1_w, t1_h;
    lcd_get_font_bounds_lc("Release after vibration", &Org_01, 0, 0, 1, &t1_x1, &t1_y1, &t1_w, &t1_h);
    int t1_cx = abs_x + ((128 - t1_w) / 2);
    lcd_draw_font_lc(t1_cx, abs_y + 60, "Release after vibration", &Org_01, 1, 1);

    // Line 2
    int t2_x1, t2_y1, t2_w, t2_h;
    lcd_get_font_bounds_lc("stops and screen clears.", &Org_01, 0, 0, 1, &t2_x1, &t2_y1, &t2_w, &t2_h);
    int t2_cx = abs_x + ((128 - t2_w) / 2);
    lcd_draw_font_lc(t2_cx, abs_y + 72, "stops and screen clears.", &Org_01, 1, 1);

    // Line 3
    int t3_x1, t3_y1, t3_w, t3_h;
    lcd_get_font_bounds_lc("Connect to USB", &Org_01, 0, 0, 1, &t3_x1, &t3_y1, &t3_w, &t3_h);
    int t3_cx = abs_x + ((128 - t3_w) / 2);
    lcd_draw_font_lc(t3_cx, abs_y + 90, "Connect to USB", &Org_01, 1, 1);
}

int settings_firmware(void) {
    mixel_node_t root_node, top_bar_node, content_node;
    layouts_top_bar_data_t top_bar_data = { "FW Update", ICON_SMARTPHONE };

    mixel_node_init(&root_node, 0, 0, 128, 128, false, false, NULL);

    mixel_node_init(&top_bar_node, 0, 0, 128, 16, false, false, layouts_render_top_bar);
    top_bar_node.user_data = &top_bar_data;
    mixel_node_add_child(&root_node, &top_bar_node);

    mixel_node_init(&content_node, 0, 16, 128, 112, false, false, render_fw_page);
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

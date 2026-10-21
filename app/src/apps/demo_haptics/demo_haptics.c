#include <stdbool.h>
#include <input/input_hal.h>
#include <haptics/haptics_hal.h>
#include <lcd/lcd_hal.h>
#include <lcd/lcd_prim.h>
#include <lcd/fonts/Org_01.h>
#include <lcd/fonts/Mirror_Icons12.h>
#include <apps/app_registry.h>

int demo_haptics(void) {
    const struct input_hal_device *input = input_handle();

    bool curr_up_state, curr_down_state, curr_select_state, curr_back_state;
    bool last_up_state = false, last_down_state = false, last_select_state = false, last_back_state = false;
    bool changed = true;
    int effect_num = 0;

    while (1) {
        curr_up_state = input_get(&input->up);
        curr_down_state = input_get(&input->down);
        curr_select_state = input_get(&input->select);
        curr_back_state = input_get(&input->back);

        if (curr_up_state && !last_up_state && effect_num < 124 ) {
            effect_num++;
            changed = true;
        }
        if (curr_down_state && !last_down_state && effect_num > 0) {
            effect_num--;
            changed = true;
        }
        if (curr_select_state && !last_select_state) {
            struct drv2605_rom_data cur_effect = haptics_effect_single(effect_num);
            haptics_play(&cur_effect);
            k_msleep(250);
        }
        if (curr_back_state && !last_back_state) {
            input_wait(&input->back, false, 1000);
            return 0;
        }

        if (changed) {
            char str[34];
            snprintf(str, sizeof(str), "%d", effect_num);

            lcd_clear(0);
            lcd_draw_font_lc(10, 10, "Effect #", &Org_01, 1, 2);
            lcd_draw_font_lc(10, 25, str, &Org_01, 1, 7);
            lcd_update();
            changed = false;

            k_msleep(250);
        }

        k_msleep(33);
    }

    return 0;
}

APP_REGISTER(haptics_demo, "Haptic Demo", ICON_VIBRATE, demo_haptics);

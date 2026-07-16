#include "haptics_hal.h"
#include <zephyr/logging/log.h>
#include <zephyr/drivers/haptics.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(haptics, LOG_LEVEL_INF);

static const struct device *haptics_dev = NULL;

/* init the haptics driver IC */
const struct device *haptics_init(void) {
    haptics_dev = DEVICE_DT_GET(DT_NODELABEL(drv2605l));

	if (!haptics_dev) {
		LOG_ERR("DRV2605 not found");
		return NULL;
	} else if (!device_is_ready(haptics_dev)) {
		LOG_ERR("DRV2605 not ready");
		return NULL;
	}

    LOG_INF("Haptics init done");
    return haptics_dev;
}

const struct device *haptics_handle(void) {
    return haptics_dev;
}

/* load and play a haptic effect from a ROM data structure */
int haptics_play(const struct drv2605_rom_data *effect) {
    union drv2605_config_data config_data = {};
    config_data.rom_data = (struct drv2605_rom_data *)effect;

    int ret = 0;

	ret = drv2605_haptic_config(haptics_dev, DRV2605_HAPTICS_SOURCE_ROM, &config_data);
	if (ret < 0) {
		LOG_ERR("DRV2605 ROM conf fail");
		return ret;
	}

	ret = haptics_start_output(haptics_dev);
	if (ret < 0) {
	    LOG_ERR("DRV2605 event start fail");
		return ret;
	}

	return ret;
}


/* pre-defined sequences */

const struct drv2605_rom_data haptics_seq_click = {
	.library = DRV2605_LIBRARY_LRA,
	.trigger = DRV2605_MODE_INTERNAL_TRIGGER,
	.seq_regs[0] = 1,
	.seq_regs[1] = 0,
};

const struct drv2605_rom_data haptics_seq_escalate = {
	.library = DRV2605_LIBRARY_LRA,
	.trigger = DRV2605_MODE_INTERNAL_TRIGGER,
	.seq_regs[0] = 1,
	.seq_regs[1] = DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(50),
	.seq_regs[2] = 2,
	.seq_regs[3] = DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(50),
	.seq_regs[4] = 3,
	.seq_regs[5] = DRV2605_WAVEFORM_SEQUENCER_WAIT_MS(50),
	.seq_regs[6] = 4,
	.seq_regs[7] = 0,
};

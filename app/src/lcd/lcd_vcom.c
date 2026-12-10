#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <gpiote_nrfx.h>
#include <nrfx_gpiote.h>
#include <helpers/nrfx_gppi.h>
#include <nrfx_rtc.h>

LOG_MODULE_REGISTER(sharp_vcom, LOG_LEVEL_INF);

#define VCOM_NODE    DT_ALIAS(extcom)
#define VCOM_PIN     NRF_DT_GPIOS_TO_PSEL(VCOM_NODE, gpios)
#define GPIOTE_INST  NRF_DT_GPIOTE_INST(VCOM_NODE, gpios)
#define GPIOTE_NODE  DT_NODELABEL(_CONCAT(gpiote, GPIOTE_INST))

#define VCOM_FREQ_HZ DT_PROP(VCOM_NODE, vcom_frequency)
#define RTC_TICKS_PER_TOGGLE (32768 / (VCOM_FREQ_HZ * 2))

BUILD_ASSERT(VCOM_FREQ_HZ > 0, "VCOM frequency must be greater than 0");
BUILD_ASSERT(RTC_TICKS_PER_TOGGLE <= 0xFFFFFF, "Frequency is too low, exceeds 24-bit RTC limit");

static nrfx_rtc_t rtc = NRFX_RTC_INSTANCE(NRF_RTC2);

bool lcd_vcom_init(void) {
	int rv;
	uint8_t out_channel;

	/* We need two separate PPI channels now */
	nrfx_gppi_handle_t ppi_handle_toggle;
	nrfx_gppi_handle_t ppi_handle_clear;

	static nrfx_gpiote_t *gpiote = &GPIOTE_NRFX_INST_BY_NODE(GPIOTE_NODE);

	/* --- GPIOTE SETUP --- */
	if (!nrfx_gpiote_init_check(gpiote)) {
		rv = nrfx_gpiote_init(gpiote, 0);
		if (rv != 0) {
			LOG_ERR("VCOM GPIOTE err: %d", rv);
			return false;
		}
	}

	rv = nrfx_gpiote_channel_alloc(gpiote, &out_channel);
	if (rv != 0) {
		LOG_ERR("VCOM CHL ALLLOC err: %d", rv);
		return false;
	}

	static const nrfx_gpiote_output_config_t output_config = {
		.drive = NRF_GPIO_PIN_S0S1,
		.input_connect = NRF_GPIO_PIN_INPUT_DISCONNECT,
		.pull = NRF_GPIO_PIN_NOPULL,
	};

	const nrfx_gpiote_task_config_t task_config = {
		.task_ch = out_channel,
		.polarity = NRF_GPIOTE_POLARITY_TOGGLE,
		.init_val = 1,
	};

	rv = nrfx_gpiote_output_configure(gpiote, VCOM_PIN, &output_config, &task_config);
	if (rv != 0) {
		LOG_ERR("VCOM CFG err: %d", rv);
		return false;
	}

	nrfx_gpiote_out_task_enable(gpiote, VCOM_PIN);


	/* --- RTC SETUP --- */
	nrfx_rtc_config_t rtc_config = NRFX_RTC_DEFAULT_CONFIG;
	rtc_config.prescaler = 0;

	rv = nrfx_rtc_init(&rtc, &rtc_config, NULL);
	if (rv != 0) {
		LOG_ERR("VCOM RTC err: %d", rv);
		return false;
	}

	nrfx_rtc_cc_set(&rtc, 0, RTC_TICKS_PER_TOGGLE, false);

	/* PPI Channel 1: Connect RTC Compare 0 to toggle the VCOM pin */
	rv = nrfx_gppi_conn_alloc(nrfx_rtc_event_address_get(&rtc, NRF_RTC_EVENT_COMPARE_0),
				  nrfx_gpiote_out_task_address_get(gpiote, VCOM_PIN),
				  &ppi_handle_toggle);
	if (rv != 0) {
		LOG_ERR("VCOM PPI err: %d", rv);
		return false;
	}

	/* PPI Channel 2: Connect RTC Compare 0 to clear the RTC counter */
	rv = nrfx_gppi_conn_alloc(nrfx_rtc_event_address_get(&rtc, NRF_RTC_EVENT_COMPARE_0),
				  nrfx_rtc_task_address_get(&rtc, NRF_RTC_TASK_CLEAR),
				  &ppi_handle_clear);
	if (rv != 0) {
		LOG_ERR("VCOM PPI clr err: %d", rv);
		return false;
	}

	nrfx_gppi_conn_enable(ppi_handle_toggle);
	nrfx_gppi_conn_enable(ppi_handle_clear);

	/* Finally, start the RTC */
	nrfx_rtc_enable(&rtc);

	LOG_INF("VCOM init %d Hz", VCOM_FREQ_HZ);

	return true;
}

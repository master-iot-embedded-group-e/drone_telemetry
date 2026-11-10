#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include "control.h"
#include "rgb.h"
#include "button.h"

LOG_MODULE_REGISTER(control, LOG_LEVEL_INF);

K_EVENT_DEFINE(e_enable_devices);

const char *state_string[5] = {"RESERVED", "TEST", "NORMAL", "SIMU", "ADVANCED"};

static bool rgb_equal(const rgb_t *a, const rgb_t *b)
{
	return a->red == b->red && a->green == b->green && a->blue == b->blue;
}

static void set_rgb_color(rgb_t *last_rgb, bool red, bool green, bool blue)
{
	const rgb_t rgb = {.red = red, .green = green, .blue = blue};

	// fsm() runs on every LDR sample (2 s): only touch the GPIOs when the
	// colour actually changes.
	if (rgb_equal(&rgb, last_rgb))
	{
		return;
	}

	int err = rgb_set(red, green, blue);
	if (err < 0)
	{
		// last_rgb is kept, so the next fsm() call retries the write.
		LOG_ERR("could not set the RGB LED: %d", err);
		return;
	}
	*last_rgb = rgb;
}

void fsm(Fsm_t *state, ldr_t *ldr, rgb_t *last_rgb, uint32_t button_event)
{
	// State evaluation
	Fsm_t new_state = *state;
	if (button_event == EV_BUTTON) {
		new_state = (*state + 1) & 0x03;
		if (new_state == 0) new_state = FSM_INITIAL_STATE;
	}

	// Evaluate and store new state
	if (*state != new_state)
	{
		LOG_INF("fsm: %s", state_string[new_state]);
		if (new_state == TEST)
		{
			LOG_INF("System TEST");
		}
	}
	*state = new_state;

	// Evaluate outputs
	switch ((uint8_t)*state)
	{
	case TEST:
		set_rgb_color(last_rgb, false, false, true);
		break;
	case NORMAL:
		k_event_post(&e_enable_devices, EV_ADC_ON);
		if (ldr->brightness < 33)
		{
			set_rgb_color(last_rgb, true, false, false);
		}
		else if (ldr->brightness <= 66 && ldr->brightness >= 33)
		{
			set_rgb_color(last_rgb, true, true, false);
		}
		else if (ldr->brightness > 66)
		{
			set_rgb_color(last_rgb, false, true, false);
		}
		break;

	case SIMU:
		set_rgb_color(last_rgb, true, true, true);
		k_event_clear(&e_enable_devices, EV_ADC_ON);
		break;


	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)*state);
		break;
	}
}

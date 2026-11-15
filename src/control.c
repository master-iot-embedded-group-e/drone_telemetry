#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include "control.h"
#include "rgb.h"
#include "button.h"

LOG_MODULE_REGISTER(control, APP_LOG_LEVEL);

K_EVENT_DEFINE(e_enable_devices);

const char *state_string[5] = {"RESERVED", "TEST", "NORMAL", "SIMU", "ADVANCED"};

void fsm(Fsm_t *state, uint8_t brightness, rgb_t *last_rgb, uint32_t button_event)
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
		rgb_set_color(last_rgb, (rgb_t){.blue = true});
		break;
	case NORMAL:
		k_event_post(&e_enable_devices, EV_ADC_ON);
		if (brightness < 33)
		{
			rgb_set_color(last_rgb, (rgb_t){.red = true});
		}
		else if (brightness <= 66 && brightness >= 33)
		{
			rgb_set_color(last_rgb, (rgb_t){.red = true, .green = true});
		}
		else if (brightness > 66)
		{
			rgb_set_color(last_rgb, (rgb_t){.green = true});
		}
		break;

	case SIMU:
		rgb_set_color(last_rgb, (rgb_t){.red = true, .green = true, .blue = true});
		break;


	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)*state);
		break;
	}
}

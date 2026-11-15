#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include "control.h"
#include "rgb.h"
#include "button.h"
#include "test_mode_report.h"

LOG_MODULE_REGISTER(control, APP_LOG_LEVEL);

K_EVENT_DEFINE(e_enable_devices);

const char *state_string[5] = {"RESERVED", "TEST", "NORMAL", "SIMU", "ADVANCED"};

void fsm(Control_t *control)
{
	// State evaluation
	Fsm_t new_state = control->state;
	if (control->event_bits == EV_BUTTON) {
		new_state = (control->state + 1) & 0x03;
		if (new_state == 0) new_state = FSM_INITIAL_STATE;
	}

	// Evaluate and store new state
	if (control->state != new_state)
	{
		LOG_INF("fsm: %s", state_string[new_state]);
		if (new_state == TEST)
		{
			LOG_INF("System TEST");
		}
	}
	control->state = new_state;

	// Evaluate outputs
	switch ((uint8_t)control->state)
	{
	case TEST:
		rgb_set_color((rgb_t){.blue = true});
		control->loop_period = TEST_REPORT_PERIOD_MS;
		break;
	case NORMAL:
		k_event_post(&e_enable_devices, EV_ADC_ON);
		if (brightness < 33)
		{
			rgb_set_color((rgb_t){.red = true});
		}
		else if (brightness <= 66 && brightness >= 33)
		{
			rgb_set_color((rgb_t){.red = true, .green = true});
		}
		else if (brightness > 66)
		{
			rgb_set_color((rgb_t){.green = true});
		}
		break;

	case SIMU:
		control->loop_period = SIMU_REPORT_PERIOD_MS;
		rgb_set_color((rgb_t){.red = true, .green = true, .blue = true});
		break;


	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)control->state);
		break;
	}
}

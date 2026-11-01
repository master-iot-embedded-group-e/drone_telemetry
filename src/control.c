#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include "control.h"
#include "rgb.h"
#include "button.h"

LOG_MODULE_REGISTER(control, LOG_LEVEL_INF);

K_EVENT_DEFINE(e_enable_devices);

typedef enum
{
	TEST,
	NORMAL,
	SIMU,
	ADVANCED
} Fsm_t;
static const char *state_string[4] = {"TEST", "NORMAL", "SIMU", "ADVANCED"};

// Colour last written to the LED. Local to this file now that it no longer
// travels between threads.
typedef struct
{
	bool blue;
	bool red;
	bool green;
} rgb_t;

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

static void fsm(Fsm_t *state, ldr_t *ldr, rgb_t *last_rgb)
{
	// State evaluation
	Fsm_t new_state = *state;
	new_state = (*state + 1) & 0x03;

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

	case ADVANCED:
		set_rgb_color(last_rgb, false, true, true);
		k_event_clear(&e_enable_devices, EV_ADC_ON);
		break;

	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)*state);
		break;
	}
}

int control_run(void)
{
	ldr_t ldr_data = {
		.brightness = 0,
	};
	Fsm_t fsm_state = TEST;
	// The LEDs are configured GPIO_OUTPUT_INACTIVE, so they start off.
	rgb_t last_rgb = {0};
	int err_button = button_init();
	if (err_button < 0)
	{
		LOG_ERR("could not initialize the button: %d", err_button);
		return err_button;
	}

	// Create poll structures
	struct k_poll_event events[1] = {
		K_POLL_EVENT_INITIALIZER(
			K_POLL_TYPE_MSGQ_DATA_AVAILABLE,
			K_POLL_MODE_NOTIFY_ONLY,
			&q_ldr_data)};

	int err_rgb = rgb_init();
	if (err_rgb < 0)
	{
		LOG_ERR("could not initialize the RGB LED: %d", err_rgb);
		return err_rgb;
	}

	// Enable at init the ADC measurements.
	k_event_post(&e_enable_devices, EV_ADC_ON);

	// Wait for the first valid LDR measurement before starting the control logic
	if (k_msgq_get(&q_ldr_data, &ldr_data, K_FOREVER) == 0)
	{
		// Zephyr API requests to reset the event state after attending it.
		events[0].state = K_POLL_STATE_NOT_READY;
	}

	LOG_INF("control init");
	LOG_INF("fsm: %s", state_string[fsm_state]);
	// This first call has ldr data so the LED turns on without additional 2 sec wait
	fsm(&fsm_state, &ldr_data, &last_rgb);

	while (1)
	{
		// This is where the thread actually stops until new events
		int err_button_event = button_wait(K_FOREVER);
		if (err_button_event < 0)
		{
			LOG_ERR("error waiting for button event: %d", err_button_event);
			return err_button_event;
		}
		fsm(&fsm_state, &ldr_data, &last_rgb);
		if (events[0].state == K_POLL_STATE_MSGQ_DATA_AVAILABLE)
		{
			// Queued lectures would be read in the next loop as k_poll would return another one.
			if (k_msgq_get(&q_ldr_data, &ldr_data, K_NO_WAIT) == 0)
			{
				fsm(&fsm_state, &ldr_data, &last_rgb);
				// Zephyr API requests to reset the event state after attending it.
				events[0].state = K_POLL_STATE_NOT_READY;
			}
		}
	}
}

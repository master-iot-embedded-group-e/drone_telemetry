#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include "interface.h"
#include "control.h"
#include "button.h"
#include "rgb.h"
#include "pa6h.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

// Instantiating message queues for LDR and GPS data
K_MSGQ_DEFINE(q_ldr_data, sizeof(ldr_t), MAX_NUMBER_OF_MESSAGES, 1);
K_MSGQ_DEFINE(q_gps_data, sizeof(pa6h_nmea_sentence), MAX_NUMBER_OF_MESSAGES, 1);

int main(void)
{
	printk("  Embedded Platforms and Communications for IoT\n \
              Drone Telemetry\n \
              GitHub Repo: \n \
                https://github.com/master-iot-embedded-group-e/brightness_control\n \
              Authors:\n \
                - Omar Pineiro\n \
                - Carlos Egea\n\n");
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

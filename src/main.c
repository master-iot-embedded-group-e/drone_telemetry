#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include "interface.h"
#include "control.h"
#include "button.h"
#include "rgb.h"
#include "pa6h.h"
#include "imu.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

// Instantiating message queues for LDR and GPS data
K_MSGQ_DEFINE(q_ldr_data, sizeof(ldr_t), MAX_NUMBER_OF_MESSAGES, 1);
K_MSGQ_DEFINE(q_gps_data, sizeof(pa6h_nmea_sentence), MAX_NUMBER_OF_MESSAGES, 1);
K_EVENT_DEFINE(e_inputs);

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
	Fsm_t fsm_state = FSM_INITIAL_STATE;
	// The LEDs are configured GPIO_OUTPUT_INACTIVE, so they start off.
	rgb_t last_rgb = {0};
	uint32_t ev_bits = 0;

	int err_button = button_init();
	if (err_button < 0)
	{
		LOG_ERR("could not initialize the button: %d", err_button);
		return err_button;
	}

	int err_rgb = rgb_init();
	if (err_rgb < 0)
	{
		LOG_ERR("could not initialize the RGB LED: %d", err_rgb);
		return err_rgb;
	}

	int err_imu = imu_init();
	if (err_imu < 0)
	{
		LOG_ERR("could not initialize the IMU: %d", err_imu);
	}

	// Enable at init the ADC measurements.
	k_event_post(&e_enable_devices, EV_ADC_ON);

	LOG_INF("control init");
	LOG_INF("fsm: %s", state_string[fsm_state]);

	while (1)
	{
		// This is where the thread actually stops until new events
		ev_bits = k_event_wait_safe(&e_inputs, EV_BUTTON | EV_LDR, false, K_FOREVER);
		if (ev_bits & EV_LDR)
		{
			// Queued lectures would be read in the next loop.
			while (k_msgq_get(&q_ldr_data, &ldr_data, K_NO_WAIT) == 0) {}
		}
		fsm(&fsm_state, &ldr_data, &last_rgb, ev_bits);
	}
}

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include "interface.h"
#include "control.h"
#include "button.h"
#include "rgb.h"
#include "imu.h"
#include "ldr.h"
#include "gps.h"
#include "temp_hum.h"
#include "test_mode_report.h"

LOG_MODULE_REGISTER(main, APP_LOG_LEVEL);

K_EVENT_DEFINE(e_inputs);

static void tick_timer_expiry(struct k_timer *timer)
{
	k_event_post(&e_inputs, EV_TICK);
}

static K_TIMER_DEFINE(tick_timer, tick_timer_expiry, NULL);

static void test_report_print(void)
{
	static char buf[TEST_REPORT_MAX_LEN];
	struct gps_snapshot gps;
	struct imu_snapshot imu;
	struct ldr_snapshot ldr;
	struct temp_hum_snapshot env;

	gps_snapshot_get(&gps);
	imu_snapshot_get(&imu);
	ldr_snapshot_get(&ldr);
	temp_hum_snapshot_get(&env);

	size_t n = test_report_format(buf, sizeof(buf), &gps, &imu, &ldr, &env);
	if (n >= sizeof(buf))
	{
		LOG_WRN("test report truncated: %zu B", n);
	}
	printk("%s\n", buf);
}

int main(void)
{
	printk("  Embedded Platforms and Communications for IoT\n \
              Drone Telemetry\n \
              GitHub Repo: \n \
                https://github.com/master-iot-embedded-group-e/brightness_control\n \
              Authors:\n \
                - Omar Pineiro\n \
                - Carlos Egea\n\n");
	struct ldr_snapshot ldr;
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
	ldr_snapshot_get(&ldr);
	fsm(&fsm_state, ldr.brightness, &last_rgb, 0);
	k_timer_start(&tick_timer, K_MSEC(TEST_REPORT_PERIOD_MS), K_MSEC(TEST_REPORT_PERIOD_MS));

	while (1)
	{
		// This is where the thread actually stops until new events
		ev_bits = k_event_wait_safe(&e_inputs, EV_BUTTON | EV_TICK, false, K_FOREVER);
		ldr_snapshot_get(&ldr);
		fsm(&fsm_state, ldr.brightness, &last_rgb, ev_bits & EV_BUTTON);
		if ((ev_bits & EV_TICK) && fsm_state == TEST)
		{
			test_report_print();
			k_timer_start(&tick_timer, K_MSEC(TEST_REPORT_PERIOD_MS), K_MSEC(TEST_REPORT_PERIOD_MS));
		}
		if ((ev_bits & EV_TICK) && SIMU == fsm_state) {
			k_timer_start(&tick_timer, K_MSEC(SIMU_REPORT_PERIOD_MS), K_MSEC(SIMU_REPORT_PERIOD_MS));

		}
	}
}

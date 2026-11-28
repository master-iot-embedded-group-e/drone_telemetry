#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log_ctrl.h>
#include "interface.h"
#include "control.h"
#include "button.h"
#include "rgb.h"
#include "imu.h"

LOG_MODULE_REGISTER(main, APP_LOG_LEVEL);

K_EVENT_DEFINE(e_inputs);

static void tick_timer_expiry(struct k_timer *timer)
{
	k_event_post(&e_inputs, EV_TICK);
}

static K_TIMER_DEFINE(tick_timer, tick_timer_expiry, NULL);

int main(void)
{
	// Variables for update management
	static const struct device *const uart_mcumgr_dev =
		DEVICE_DT_GET(DT_CHOSEN(zephyr_uart_mcumgr));
	bool img_is_confirmed = boot_is_img_confirmed();
	// end of variables for update management
	printk("  Embedded Platforms and Communications for IoT\n \
              Drone Telemetry\n \
              GitHub Repo: \n \
                https://github.com/master-iot-embedded-group-e/brightness_control\n \
              Authors:\n \
                - Omar Pineiro\n \
                - Carlos Egea\n\n");
	static Control_t control = {
		.state = FSM_INITIAL_STATE,
		.drone = {.state = IDLE},
		.event_bits = 0,
		.loop_period = TEST_REPORT_PERIOD_MS
	};
	uint32_t loop_period = control.loop_period;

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
	else
	{
		rgb_blink((rgb_t){.blue = true}, 200, IMU_CALIB_MS + 200);
	}

	// Enable at init the ADC measurements.
	k_event_post(&e_enable_devices, EV_ADC_ON);

	LOG_INF("control init");
	fsm(&control);
	k_timer_start(&tick_timer, K_MSEC(control.loop_period), K_MSEC(control.loop_period));

	while (1)
	{
		// This is where the thread actually stops until new events
		control.event_bits = k_event_wait_safe(&e_inputs, EV_BUTTON | EV_TICK | EV_IMU, false, K_FOREVER);
		if (control.event_bits){
			fsm(&control);
		}

		if (loop_period != control.loop_period) {
			k_timer_start(&tick_timer, K_MSEC(control.loop_period), K_MSEC(control.loop_period));
			loop_period = control.loop_period;
		}

		// Verify that we have a version that can be updated 
		// This is the only verification for confirm the binary.
		if (!img_is_confirmed ) {
			if (device_is_ready(uart_mcumgr_dev)) {
				img_is_confirmed = 0 == boot_write_img_confirmed();
			}
			else printk("UPDATE PORT NOT AVAILABLE. REVERTING SWAPP\n");
			if (img_is_confirmed) printk("BIN IMAGE CONFIRMED\n");
			else {
				printk("BIN IMAGE NOT CONFIRMED\n");
				printk("RESET...\n");
				log_flush();
				sys_reboot(SYS_REBOOT_COLD);
			}
		}
	}
}

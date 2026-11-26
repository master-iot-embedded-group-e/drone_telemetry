#include <math.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include "interface.h"
#include "control.h"
#include "rgb.h"
#include "button.h"
#include "report.h"

LOG_MODULE_REGISTER(control, APP_LOG_LEVEL);

#define DRONE_INACTIVE_SAMPLES  150   // 3 s at rest: -> IDLE, clears a crash

K_EVENT_DEFINE(e_enable_devices);

static const struct device *const console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));

const char *state_string[5] = {"RESERVED", "TEST", "NORMAL", "SIMU", "ADVANCED"};
static const char *drone_string[4] = {"RESERVED", "IDLE", "FLYING", "PROBLEM"};
static void drone(Control_t *control);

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

static void simu_report_print(Drone_State_t drone)
{
	static char buf[SIMU_FRAME_BUF_LEN];
	static uint16_t seq;
	struct gps_snapshot gps;
	struct imu_snapshot imu;
	struct ldr_snapshot ldr;
	struct temp_hum_snapshot env;

	gps_snapshot_get(&gps);
	imu_snapshot_get(&imu);
	ldr_snapshot_get(&ldr);
	temp_hum_snapshot_get(&env);

	const struct simu_meta meta = {
		.seq = seq++,
		.tms = (uint32_t)k_uptime_get(),
		.drone = drone,
		.flags = SIMU_FLAG_INERTIAL_ONLY | SIMU_FLAG_YAW_UNRELIABLE,
	};

	size_t n = simu_report_format(buf, sizeof(buf), &meta, &gps, &imu, &ldr, &env);
	if (n >= sizeof(buf))
	{
		LOG_WRN("simu frame truncated: %zu B", n);
		return;
	}
	if (!device_is_ready(console))
	{
		return;
	}
	for (size_t i = 0; i < n; i++)
	{
		uart_poll_out(console, buf[i]);
	}
}

void fsm(Control_t *control)
{
	// State evaluation
	Fsm_t new_state = control->state;
	if (control->event_bits & EV_BUTTON) {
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

	if (control->event_bits & EV_IMU)
	{
		drone(control);
	}

	// Evaluate outputs
	switch ((uint8_t)control->state)
	{
	case TEST:
		rgb_set_color((rgb_t){.blue = true});
		control->loop_period = TEST_REPORT_PERIOD_MS;
		if (control->event_bits & EV_TICK)
		{
			test_report_print();
		}
		break;
	case NORMAL:
		rgb_set_color((rgb_t){
				.green = (control->drone.state == FLYING) || (control->drone.state == IDLE),
				.red = (control->drone.state == PROBLEM) || (control->drone.state == FLYING),
				.blue = false});
		control->loop_period = NORMAL_REPORT_PERIOD_MS;
		if (control->event_bits & EV_TICK)
		{
			test_report_print();
		}
		break;

	case SIMU:
		control->loop_period = SIMU_REPORT_PERIOD_MS;
		rgb_set_color((rgb_t){.red = true, .green = true, .blue = true});
		if (control->event_bits & EV_TICK)
		{
			simu_report_print(control->drone.state);
		}
		break;


	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)control->state);
		break;
	}
}

// Debounce counter: consecutive samples meeting cond (saturating), 0 as soon as
// one does not. The caller compares it with the number of samples required.
static uint16_t debounce_count(uint16_t n, bool cond)
{
	if (!cond)
	{
		return 0;
	}
	else if (n < UINT16_MAX)
	{
		return n + 1;
	}
	else
	{
		return n;
	}
}

static void drone(Control_t *control)
{
	Drone_t *d = &control->drone;
	struct imu_snapshot imu;

	imu_snapshot_get(&imu);

	// Inputs evaluation
	d->invalid_n = debounce_count(d->invalid_n, !imu.valid);
	if (imu.valid)
	{
		// |a| -> mod of acceleration. Meaning:
		// G (9,81 ms2) means idle (reposo)
		// <- G -> moves arround G means that is moving somewhat
		// 0G means free fall 
		// > 3G (30 m/s2) means a crash.
		//
		// |g| -> mod of gyro. Meaning:
		// How fast the drone rotates.
		// idle should give 0 º/s
		const accel_ms2_t *a = &imu.accel_ms2;
		const gyro_dps_t *g = &imu.gyro_dps;
		float acc = sqrtf(a->x * a->x + a->y * a->y + a->z * a->z);
		float rate = sqrtf(g->x * g->x + g->y * g->y + g->z * g->z);
		// we are moving if we are having changes from G
		// or if we rotate over 10º in one second
		bool active = (fabsf(acc - 9.81f) > 0.5f) || (rate > 10.0f);
		// tilted over if we have pitch or roll over 60º
		bool tilted = (fabsf(imu.att_deg.roll) > 60.0f) ||
			      (fabsf(imu.att_deg.pitch) > 60.0f);

		d->active_n = debounce_count(d->active_n, active);
		d->inactive_n = debounce_count(d->inactive_n, !active);
		d->freefall_n = debounce_count(d->freefall_n, acc < 3.0f);
		d->tilted_n = debounce_count(d->tilted_n, tilted);

		if ((acc > 30.0f) || (d->freefall_n >= 5))
		{
			d->crash = true;
		}
		if (d->inactive_n >= DRONE_INACTIVE_SAMPLES)
		{
			d->crash = false;
		}
	}
	else
	{
		// No data, no evidence of motion or rest.
		d->active_n = 0;
		d->inactive_n = 0;
	}

	Drone_State_t new_state = d->state;
	if (d->crash || (d->tilted_n >= 25) || (d->invalid_n >= 10))
	{
		new_state = PROBLEM;
	}
	else if (d->inactive_n >= DRONE_INACTIVE_SAMPLES)
	{
		new_state = IDLE;
	}
	else if (d->active_n >= 10)
	{
		new_state = FLYING;
	}

	// Evaluate and store new state
	if (d->state != new_state)
	{
		LOG_INF("drone: %s", drone_string[new_state]);
	}
	d->state = new_state;

	// Evaluate outputs
	switch ((uint8_t)d->state)
	{
	case IDLE:
		break;
	case FLYING:
		break;
	case PROBLEM:
		break;
	default:
		LOG_WRN("Unexpected drone state: %d", (uint8_t)d->state);
		break;
	}
}

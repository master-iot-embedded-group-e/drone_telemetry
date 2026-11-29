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

const char *state_string[5] = {"RESERVED", "TEST", "NORMAL", "SIMU"};
static const char *drone_string[4] = {"RESERVED", "IDLE", "FLYING", "PROBLEM"};
static void drone(Control_t *control);

static void test_report_print(const Control_t *control)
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

	size_t n = test_report_format(buf, sizeof(buf), state_string[control->state],
				      drone_string[control->drone.state], &gps, &imu, &ldr, &env);
	if (n >= sizeof(buf))
	{
		LOG_WRN("test report truncated: %zu B", n);
	}
	printk("%s\n", buf);
}

static void stat_add(Stat_t *s, float v)
{
	if (s->n == 0)
	{
		s->min = v;
		s->max = v;
	}
	s->sum += v;
	s->min = MIN(s->min, v);
	s->max = MAX(s->max, v);
	s->n++;
}

static void normal_stats(Stats_t *s, uint32_t event_bits)
{
	if (event_bits & EV_IMU)
	{
		struct imu_snapshot imu;

		imu_snapshot_get(&imu);
		if (imu.valid)
		{
			const accel_ms2_t *a = &imu.accel_ms2;
			const gyro_dps_t *g = &imu.gyro_dps;

			stat_add(&s->acc, sqrtf(a->x * a->x + a->y * a->y + a->z * a->z));
			stat_add(&s->rate, sqrtf(g->x * g->x + g->y * g->y + g->z * g->z));
		}
	}

	if (event_bits & EV_TICK)
	{
		struct ldr_snapshot ldr;
		struct temp_hum_snapshot env;

		ldr_snapshot_get(&ldr);
		temp_hum_snapshot_get(&env);
		if (ldr.valid)
		{
			stat_add(&s->light, (float)ldr.percentage);
		}
		if (env.valid)
		{
			stat_add(&s->temp, env.temp_c);
			stat_add(&s->hum, env.hum_pct);
		}
		s->ticks++;
	}
}

static void stats_report_print(const Stats_t *stats)
{
	static char buf[TEST_REPORT_MAX_LEN];

	stats_report_format(buf, sizeof(buf), stats);
	printk("%s\n", buf);
}

static void simu_report_print(const Drone_t *drone)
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
		.drone = drone->state,
		.flags = SIMU_FLAG_INERTIAL_ONLY | SIMU_FLAG_YAW_UNRELIABLE |
			 (drone->crash ? SIMU_FLAG_IMPACT : 0),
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
	bool entered = (control->state != new_state);
	if (entered)
	{
		LOG_INF("fsm: %s", state_string[new_state]);
		if (new_state == TEST)
		{
			LOG_INF("System TEST");
		}
		if (new_state == NORMAL)
		{
			LOG_INF("System NORMAL");
			control->stats = (Stats_t){0};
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
		if ((control->event_bits & EV_TICK) || entered)
		{
			test_report_print(control);
		}
		break;
	case NORMAL:
		control->loop_period = NORMAL_REPORT_PERIOD_MS;
		normal_stats(&control->stats, control->event_bits);
		if ((control->event_bits & EV_TICK) || entered)
		{
			test_report_print(control);
		}
		if (control->stats.ticks * NORMAL_REPORT_PERIOD_MS >= NORMAL_STATS_WINDOW_MS)
		{
			stats_report_print(&control->stats);
			control->stats = (Stats_t){0};
		}
		break;

	case SIMU:
		control->loop_period = SIMU_REPORT_PERIOD_MS;
		rgb_set_color((rgb_t){.red = true, .green = true, .blue = true});
		if ((control->event_bits & EV_TICK) || entered)
		{
			simu_report_print(&control->drone);
		}
		break;


	default:
		LOG_WRN("Unexpected state: %d", (uint8_t)control->state);
		break;
	}
}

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
	struct temp_hum_snapshot env;
	struct gps_snapshot gps;

	imu_snapshot_get(&imu);
	temp_hum_snapshot_get(&env);
	gps_snapshot_get(&gps);

	// Inputs evaluation
	d->invalid_n = debounce_count(d->invalid_n, !imu.valid);
	d->env_invalid_n = debounce_count(d->env_invalid_n, !env.valid);
	d->gps_invalid_n = debounce_count(d->gps_invalid_n, !gps.valid);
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
	if (d->crash || (d->tilted_n >= 25) || (d->invalid_n >= 10) ||
	    (d->env_invalid_n >= 150) || (d->gps_invalid_n >= 250))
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

	if (control->state != NORMAL)
	{
		return;
	}
	switch ((uint8_t)d->state)
	{
	case IDLE:
		rgb_set_color((rgb_t){.green = true});
		break;
	case FLYING:
		rgb_set_color((rgb_t){.red = true, .green = true}); // yellow
		break;
	case PROBLEM:
		rgb_set_color((rgb_t){.red = true});
		break;
	default:
		LOG_WRN("Unexpected drone state: %d", (uint8_t)d->state);
		break;
	}
}

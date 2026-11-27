#include <math.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/sensor.h>
#include "imu.h"
#include "interface.h"


/* Reference doc
 * https://www.cl.cam.ac.uk/techreports/UCAM-CL-TR-696.pdf
 */

#define PRIORITY 5
#define IMU_PERIOD_MS 20 // 50 hz
#define ATT_METHOD_GYRO 1
#define ATT_METHOD_PROJECTION 2
#define ATT_METHOD ATT_METHOD_GYRO
#define BIAS_SAMPLES  100               /* 100 x 20 ms = 2 s at rest */
#define GRAVITY_MS2 9.81f
#define STILL_ACC_MS2 0.5f
#define STILL_RATE_DPS 10.0f
#define IMU_REINIT_FAILS 50             /* 50 x 20 ms = 1 s of failed reads */

LOG_MODULE_REGISTER(imu, APP_LOG_LEVEL);

static const struct device *const mpu6050 = DEVICE_DT_GET_ONE(mpu6050);

// Shared with readers only through imu_snapshot_get().
static struct imu_snapshot snapshot;
static K_MUTEX_DEFINE(snapshot_lock);

// No expiry function: the thread synchronizes with k_timer_status_sync().
K_TIMER_DEFINE(imu_timer, NULL, NULL);

// bias gyro values
static gyro_dps_t gyro_bias;

void imu_snapshot_get(struct imu_snapshot *out)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	*out = snapshot;
	k_mutex_unlock(&snapshot_lock);
}

static void imu_snapshot_set(
	bool valid,
	int64_t *uptime_ms,
	accel_ms2_t *acc,
	gyro_dps_t *gyro,
	float *acc_norm,
	float *rate_norm,
	att_deg_t *att,
	pos_m_t *pos,
	vel_ms_t *vel)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	snapshot.valid = valid;
	if (NULL != uptime_ms) snapshot.uptime_ms = *uptime_ms;
	if (NULL != acc) snapshot.accel_ms2 = *acc;
	if (NULL != gyro) snapshot.gyro_dps = *gyro;
	if (NULL != acc_norm) snapshot.acc_norm_ms2 = *acc_norm;
	if (NULL != rate_norm) snapshot.rate_norm_dps = *rate_norm;
	if (NULL != att) snapshot.att_deg = *att;
	if (NULL != pos) snapshot.pos_m = *pos;
	if (NULL != vel) snapshot.vel_ms = *vel;
	k_mutex_unlock(&snapshot_lock);
}

static int imu_read(accel_ms2_t *accel, gyro_dps_t *gyro)
{
	struct sensor_value a[3];
	struct sensor_value g[3];
	int err;
	const float rad2deg = (180.0f / 3.14159265f);

	err = sensor_sample_fetch(mpu6050);
	if (err == 0)
	{
		if (NULL != accel) err = sensor_channel_get(mpu6050, SENSOR_CHAN_ACCEL_XYZ, a);
	}
	if (err == 0)
	{
		if(NULL != gyro) err = sensor_channel_get(mpu6050, SENSOR_CHAN_GYRO_XYZ, g);
	}
	if (err < 0)
	{
		return err;
	}
	if (NULL != accel){
		accel->x = sensor_value_to_float(&a[0]);
		accel->y = sensor_value_to_float(&a[1]);
		accel->z = sensor_value_to_float(&a[2]);

	}
	if(NULL != gyro){
		// The driver gives rad/s; TEST prints deg/s, so convert once here.
		gyro->x = sensor_value_to_float(&g[0]) * rad2deg;
		gyro->y = sensor_value_to_float(&g[1]) * rad2deg;
		gyro->z = sensor_value_to_float(&g[2]) * rad2deg;
	}
	return 0;
}

#if ATT_METHOD == ATT_METHOD_GYRO
static void get_att(att_deg_t *att, const gyro_dps_t *gyro,
                       const accel_ms2_t *accel, float dt_s)
{
        ARG_UNUSED(accel);
        att->roll += gyro->x * dt_s;
        att->pitch += gyro->y * dt_s;
        att->yaw += gyro->z * dt_s;
}
#elif ATT_METHOD == ATT_METHOD_PROJECTION
static void get_att(att_deg_t *att, const gyro_dps_t *gyro,
                       const accel_ms2_t *accel, float dt_s)
{
	const float rad2deg = (180.0f / 3.14159265f);
        att->roll = atan2f(accel->y, accel->z) * rad2deg;
        att->pitch = atan2f(-accel->x,
                            sqrtf(accel->y * accel->y + accel->z * accel->z)) * rad2deg;
        att->yaw += gyro->z * dt_s;
}
#endif

static void get_nav(pos_m_t *pos, vel_ms_t *vel, const accel_ms2_t *f,
		    float acc, float rate, const att_deg_t *att, float dt_s)
{
	const float deg2rad = 3.14159265f / 180.0f;

	if ((fabsf(acc - GRAVITY_MS2) < STILL_ACC_MS2) && (rate < STILL_RATE_DPS))
	{
		*vel = (vel_ms_t){0};
	}
	else
	{
		float sr = sinf(att->roll * deg2rad);
		float cr = cosf(att->roll * deg2rad);
		float sp = sinf(att->pitch * deg2rad);
		float cp = cosf(att->pitch * deg2rad);
		float sy = sinf(att->yaw * deg2rad);
		float cy = cosf(att->yaw * deg2rad);

		float ax = cy * cp * f->x + (cy * sp * sr - sy * cr) * f->y + (cy * sp * cr + sy * sr) * f->z;
		float ay = sy * cp * f->x + (sy * sp * sr + cy * cr) * f->y + (sy * sp * cr - cy * sr) * f->z;
		float az = -sp * f->x + cp * sr * f->y + cp * cr * f->z - GRAVITY_MS2;

		vel->x += ax * dt_s;
		vel->y += ay * dt_s;
		vel->z += az * dt_s;
	}
	pos->x += vel->x * dt_s;
	pos->y += vel->y * dt_s;
	pos->z += vel->z * dt_s;
}

static int gyro_bias_estimate(gyro_dps_t *bias)
{
        gyro_dps_t g;
        gyro_dps_t sum = {0};
        int samples = 0;

        for (int i = 0; i < BIAS_SAMPLES; i++)
        {
                if (imu_read(NULL, &g) == 0)
                {
                        sum.x += g.x;
                        sum.y += g.y;
                        sum.z += g.z;
                        samples++;
                }
                k_msleep(IMU_PERIOD_MS);
        }

        if (samples < BIAS_SAMPLES / 2)
        {
                return -EIO;
        }
        bias->x = sum.x / samples;
        bias->y = sum.y / samples;
        bias->z = sum.z / samples;
        return 0;
}

static int imu_reinit(void)
{
	int err = device_deinit(mpu6050);

	if (err == 0)
	{
		err = device_init(mpu6050);
	}
	LOG_WRN("re-init: %d", err);
	return err;
}

static void imu_thread(void *p1, void *p2, void *p3)
{
	accel_ms2_t accel;
	gyro_dps_t gyro;
	att_deg_t att = {0};
	pos_m_t pos = {0};
	vel_ms_t vel = {0};
	int64_t prev_ticks = 0;
	bool have_prev = false;
	uint32_t n = 0;
	uint32_t fails = 0;
	float delta_time_s = 0;
	int64_t uptime_ms = 0;

	LOG_INF("thread init, calibration running. 2 seconds steady");
	if(gyro_bias_estimate(&gyro_bias) < 0)
	{
		LOG_WRN("calibration failed");
	}
	else
	{
		k_mutex_lock(&snapshot_lock, K_FOREVER);
		snapshot.calibrated = true;
		k_mutex_unlock(&snapshot_lock);
	}
	k_timer_start(&imu_timer, K_NO_WAIT, K_MSEC(IMU_PERIOD_MS));

	while (1)
	{
		k_timer_status_sync(&imu_timer);

		int err = imu_read(&accel, &gyro);
		int64_t now_ticks = k_uptime_ticks();

		if (err < 0)
		{
			delta_time_s = 0;
			have_prev = false;
			imu_snapshot_set(
				false,
				NULL,
				NULL,
				NULL,
				NULL,
				NULL,
				NULL,
				NULL,
				NULL
			);
			LOG_ERR("read failed: %d", err);
			k_event_post(&e_inputs, EV_IMU);
			fails++;
			if (fails >= IMU_REINIT_FAILS)
			{
				imu_reinit();
				fails = 0;
			}
			continue;
		}
		fails = 0;

		// Remove the bias once
		gyro.x -= gyro_bias.x;
		gyro.y -= gyro_bias.y;
		gyro.z -= gyro_bias.z;

		float acc_norm = sqrtf(accel.x * accel.x + accel.y * accel.y + accel.z * accel.z);
		float rate_norm = sqrtf(gyro.x * gyro.x + gyro.y * gyro.y + gyro.z * gyro.z);

		if (have_prev)
		{
			delta_time_s = (float)(now_ticks - prev_ticks) / CONFIG_SYS_CLOCK_TICKS_PER_SEC;
			get_att(&att, &gyro, &accel, delta_time_s);
			get_nav(&pos, &vel, &accel, acc_norm, rate_norm, &att, delta_time_s);

		}
		prev_ticks = now_ticks;
		have_prev = true;
		uptime_ms = k_ticks_to_ms_floor64(now_ticks);
		imu_snapshot_set(
			true,
			&uptime_ms,
			&accel,
			&gyro,
			&acc_norm,
			&rate_norm,
			&att,
			&pos,
			&vel
		);
		k_event_post(&e_inputs, EV_IMU);

		// TODO(board check): remove. At rest |a| should be close to 9.81 m/s2.
		if (++n % (1000 / IMU_PERIOD_MS) == 0)
		{
			LOG_DBG("ax= %.2f m/s2 ay= %.2f m/s2 az= %.2f m/s2", (double)accel.x, (double)accel.y, (double)accel.z);
			LOG_DBG("gx= %.2f deg/s gy= %.2f deg/s gz= %.2f deg/s", (double)gyro.x, (double)gyro.y, (double)gyro.z);
			LOG_DBG("roll=%.2f deg pitch=%.1f yaw=%.2f deg",  (double)att.roll, (double)att.pitch, (double)att.yaw);
		}
	}
}

// Defined stopped (K_TICKS_FOREVER); imu_init() starts it.
K_THREAD_DEFINE(imu_thread_id, 1024, imu_thread, NULL, NULL, NULL, PRIORITY, 0,
		K_TICKS_FOREVER);

int imu_init(void)
{
	int err = 0;

	if (!device_is_ready(mpu6050))
	{
		LOG_ERR("MPU6050 not ready");
		err = -ENODEV;
	}

	k_thread_start(imu_thread_id);
	return err;
}

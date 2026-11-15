#include "test_mode_report.h"

#include <stdarg.h>
#include <stdio.h>
#include <zephyr/kernel.h>

static size_t append(char *buf, size_t len, size_t pos, const char *fmt, ...)
{
	va_list args;
	char *dst = (pos < len) ? buf + pos : NULL;
	size_t room = (pos < len) ? len - pos : 0;

	va_start(args, fmt);
	int n = vsnprintf(dst, room, fmt, args);
	va_end(args);

	return (n > 0) ? pos + (size_t)n : pos;
}

static size_t append_udeg(char *buf, size_t len, size_t pos, int32_t udeg, int int_digits)
{
	char sign = (udeg < 0) ? '-' : '+';
	uint32_t mag = (udeg < 0) ? (uint32_t)0 - (uint32_t)udeg : (uint32_t)udeg;

	return append(buf, len, pos, "%c%0*u.%06u", sign, int_digits,
		      (unsigned int)(mag / 1000000U), (unsigned int)(mag % 1000000U));
}

static size_t append_gps(char *buf, size_t len, size_t pos, const struct gps_snapshot *gps)
{
	if (!gps->valid)
	{
		return append(buf, len, pos, "GPS: n/a\n");
	}
		(unsigned int)gps->time.min, (unsigned int)gps->time.sec);

	if (0 == gps->fix)
	{
		return append(buf, len, pos,
			      "GPS: fix=0 sats=%02u lat=n/a lon=n/a alt=n/a time=%02u:%02u:%02u\n",
			      (unsigned int)gps->sats, (unsigned int)gps->time.hour,
			      (unsigned int)gps->time.min, (unsigned int)gps->time.sec);
	}

	pos = append(buf, len, pos, "GPS: fix=%u sats=%02u lat=",
		     (unsigned int)gps->fix, (unsigned int)gps->sats);
	pos = append_udeg(buf, len, pos, gps->lat_udeg, 2);
	pos = append(buf, len, pos, " lon=");
	pos = append_udeg(buf, len, pos, gps->lon_udeg, 3);
	return append(buf, len, pos, " alt=%+08.1f m time=%02u:%02u:%02u\n",
		      (double)gps->alt_m, (unsigned int)gps->time.hour,
		      (unsigned int)gps->time.min, (unsigned int)gps->time.sec);
}

static size_t append_imu(char *buf, size_t len, size_t pos, const struct imu_snapshot *imu)
{
	if (!imu->valid)
	{
		return append(buf, len, pos, "IMU: n/a\nIMU: n/a\nATT: n/a\n");
	}

	pos = append(buf, len, pos, "IMU: ax=%+07.2f m/s2 ay=%+07.2f m/s2 az=%+07.2f m/s2\n",
		     (double)imu->accel_ms2.x, (double)imu->accel_ms2.y, (double)imu->accel_ms2.z);
	pos = append(buf, len, pos, "IMU: gx=%+07.1f deg/s gy=%+07.1f deg/s gz=%+07.1f deg/s\n",
		     (double)imu->gyro_dps.x, (double)imu->gyro_dps.y, (double)imu->gyro_dps.z);
	return append(buf, len, pos, "ATT: roll=%+07.2f deg pitch=%+07.2f deg yaw=%+07.2f deg\n",
		      (double)imu->att_deg.roll, (double)imu->att_deg.pitch,
		      (double)imu->att_deg.yaw);
}

static size_t append_light(char *buf, size_t len, size_t pos, const struct ldr_snapshot *ldr)
{
	if (!ldr->valid)
	{
		return append(buf, len, pos, "LIGHT: n/a\n");
	}

	return append(buf, len, pos, "LIGHT: %05.1f %%\n", (double)ldr->percentage);
}

static size_t append_env(char *buf, size_t len, size_t pos, const struct temp_hum_snapshot *env)
{
	if (!env->valid)
	{
		return append(buf, len, pos, "ENV: n/a\n");
	}

	return append(buf, len, pos, "ENV: temp=%+06.1f C hum=%05.1f %%\n",
		      (double)env->temp_c, (double)env->hum_pct);
}

size_t test_report_format(
	char *buf,
	size_t len,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env)
{
	size_t pos = 0;

	pos = append(buf, len, pos, "MODE: TEST\n");
	pos = append_gps(buf, len, pos, gps);
	pos = append_imu(buf, len, pos, imu);
	pos = append_light(buf, len, pos, ldr);
	pos = append_env(buf, len, pos, env);
	pos = append(buf, len, pos, "STATUS: n/a\n");

	return pos;
}

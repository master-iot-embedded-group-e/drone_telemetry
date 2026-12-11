#include "report.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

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

// Day of the week (0 = Sunday). Uses Tomohiko Sakamoto's algorithm.
static uint8_t day_of_the_week(uint16_t year, uint8_t month, uint8_t day)
{
	static const uint8_t month_offset[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
	unsigned int y = year;

	if (month < 3)
		y--;
	return (uint8_t)((y + y / 4 - y / 100 + y / 400 + month_offset[month - 1] + day) % 7);
}

static uint8_t last_sunday_of_march_or_october(uint16_t year, uint8_t month)
{
	// March and October both have 31 days.
	return (uint8_t)(31 - day_of_the_week(year, month, 31));
}

/* Spain summer time (UTC+2) runs from the last Sunday of March to the last Sunday of October,
 * switching at 01:00 UTC. Outside that period the offset is UTC+1. */
static bool is_summer_time(const gps_date_t *date, uint8_t hour_utc)
{
	uint8_t last;
	if (date->month < 3 || date->month > 10)
		return false;
	if (date->month > 3 && date->month < 10)
		return true;
	// We are in March or October
	last = last_sunday_of_march_or_october(date->year, date->month);
	if (date->month == 3)
		// In March, summer time starts on the last Sunday at 01:00 UTC.
		return date->day > last || (date->day == last && hour_utc >= 1);
	// In October, summer time ends on the last Sunday at 01:00 UTC.
	return date->day < last || (date->day == last && hour_utc < 1);
}

static size_t append_time(char *buf, size_t len, size_t pos, const struct gps_snapshot *gps)
{
	// If the GPS date is not valid, we cannot determine the local time.
	if (!gps->date.valid)
		return append(buf, len, pos, " time=n/a");
	// Determine the local time offset based on whether it is summer time.
	uint8_t offset = is_summer_time(&gps->date, gps->time.hour) ? 2 : 1;
	uint8_t hour = (uint8_t)((gps->time.hour + offset) % 24);

	return append(buf, len, pos, " time=%02u:%02u:%02u", (unsigned int)hour,
				  (unsigned int)gps->time.min, (unsigned int)gps->time.sec);
}

static size_t append_gps(char *buf, size_t len, size_t pos, const struct gps_snapshot *gps)
{
	if (!gps->valid)
		return append(buf, len, pos, "GPS: n/a\n");

	if (0 == gps->fix)
	{
		pos = append(buf, len, pos,
					 "GPS: fix=0 sats=%02u lat=n/a lon=n/a alt=n/a",
					 (unsigned int)gps->sats);
		pos = append_time(buf, len, pos, gps);
		return append(buf, len, pos, "\n");
	}

	pos = append(buf, len, pos, "GPS: fix=%u sats=%02u lat=",
				 (unsigned int)gps->fix, (unsigned int)gps->sats);
	pos = append_udeg(buf, len, pos, gps->lat_udeg, 2);
	pos = append(buf, len, pos, " lon=");
	pos = append_udeg(buf, len, pos, gps->lon_udeg, 3);
	pos = append(buf, len, pos, " alt=%+08.1f m", (double)gps->alt_m);
	pos = append_time(buf, len, pos, gps);
	return append(buf, len, pos, "\n");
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
	const char *mode,
	const char *status,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env)
{
	size_t pos = 0;

	pos = append(buf, len, pos, "MODE: %s\n", mode);
	pos = append_gps(buf, len, pos, gps);
	pos = append_imu(buf, len, pos, imu);
	pos = append_light(buf, len, pos, ldr);
	pos = append_env(buf, len, pos, env);
	pos = append(buf, len, pos, "STATUS: %s\n", status);

	return pos;
}

static size_t append_stat(char *buf, size_t len, size_t pos, const char *label,
			  const Stat_t *s, const char *unit)
{
	if (s->n == 0)
	{
		return append(buf, len, pos, "%s: n/a\n", label);
	}

	return append(buf, len, pos, "%s: mean=%+08.2f min=%+08.2f max=%+08.2f %s\n", label,
		      (double)(s->sum / (float)s->n), (double)s->min, (double)s->max, unit);
}

size_t stats_report_format(char *buf, size_t len, const Stats_t *stats)
{
	size_t pos = append(buf, len, 0, "STATS: last %u s\n", NORMAL_STATS_WINDOW_MS / 1000U);

	pos = append_stat(buf, len, pos, "ACC", &stats->acc, "m/s2");
	pos = append_stat(buf, len, pos, "GYRO", &stats->rate, "deg/s");
	pos = append_stat(buf, len, pos, "LIGHT", &stats->light, "%");
	pos = append_stat(buf, len, pos, "TEMP", &stats->temp, "C");
	return append_stat(buf, len, pos, "HUM", &stats->hum, "%");
}

static double clampd(float v, double lo, double hi)
{
	double d = (double)v;

	if (isnan(d))
	{
		return 0.0;
	}
	if (d < lo)
	{
		return lo;
	}
	if (d > hi)
	{
		return hi;
	}
	return d;
}

static int32_t clamp_udeg(int32_t udeg, int32_t max)
{
	if (udeg < -max)
	{
		return -max;
	}
	if (udeg > max)
	{
		return max;
	}
	return udeg;
}

static const char *simu_state(Drone_State_t drone)
{
	switch (drone)
	{
	case IDLE:
		return "IDLE____";
	case FLYING:
		return "FLYING__";
	default:
		return "PROBLEM_";
	}
}

static uint16_t simu_flags(
	uint16_t flags,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env)
{
	if (!imu->valid)
	{
		flags |= SIMU_FLAG_IMU_INVALID;
	}
	if (!gps->valid || gps->fix == 0)
	{
		flags |= SIMU_FLAG_GPS_INVALID;
	}
	if (!ldr->valid || ldr->out_of_range)
	{
		flags |= SIMU_FLAG_LDR_INVALID;
	}
	if (!ldr->calibrated || !imu->calibrated)
	{
		flags |= SIMU_FLAG_CALIBRATION;
	}
	if (!env->valid)
	{
		flags |= SIMU_FLAG_ENV_INVALID;
	}
	return flags & SIMU_FLAGS_DEFINED;
}

size_t simu_report_format(
	char *buf,
	size_t len,
	const struct simu_meta *meta,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env)
{
	const bool fix = gps->valid && gps->fix != 0;
	size_t pos = 0;

	pos = append(buf, len, pos, "$SIMU1,%05u,%010u,%u,%02u,", (unsigned int)meta->seq,
		     (unsigned int)meta->tms, fix ? 1U : 0U,
		     fix ? (unsigned int)MIN(gps->sats, 99U) : 0U);

	pos = append_udeg(buf, len, pos, clamp_udeg(gps->lat_udeg, 90000000), 2);
	pos = append(buf, len, pos, ",");
	pos = append_udeg(buf, len, pos, clamp_udeg(gps->lon_udeg, 180000000), 3);
	pos = append(buf, len, pos, ",%+08.1f,", clampd(gps->alt_m, -99999.9, 99999.9));

	pos = append(buf, len, pos, "%+08.2f,%+08.2f,%+08.2f,",
		     clampd(imu->pos_m.x, -9999.99, 9999.99), clampd(imu->pos_m.y, -9999.99, 9999.99),
		     clampd(imu->pos_m.z, -9999.99, 9999.99));
	pos = append(buf, len, pos, "%+07.2f,%+07.2f,%+07.2f,",
		     clampd(imu->vel_ms.x, -999.99, 999.99), clampd(imu->vel_ms.y, -999.99, 999.99),
		     clampd(imu->vel_ms.z, -999.99, 999.99));

	pos = append(buf, len, pos, "%+07.2f,%+07.2f,%+07.2f,",
		     clampd(imu->att_deg.roll, -999.99, 999.99),
		     clampd(imu->att_deg.pitch, -999.99, 999.99),
		     clampd(imu->att_deg.yaw, -999.99, 999.99));
	pos = append(buf, len, pos, "%+07.2f,%+07.2f,%+07.2f,",
		     clampd(imu->accel_ms2.x, -999.99, 999.99),
		     clampd(imu->accel_ms2.y, -999.99, 999.99),
		     clampd(imu->accel_ms2.z, -999.99, 999.99));
	pos = append(buf, len, pos, "%+07.1f,%+07.1f,%+07.1f,",
		     clampd(imu->gyro_dps.x, -9999.9, 9999.9),
		     clampd(imu->gyro_dps.y, -9999.9, 9999.9),
		     clampd(imu->gyro_dps.z, -9999.9, 9999.9));

	pos = append(buf, len, pos, "%05.1f,%+06.1f,%05.1f,",
		     clampd((float)ldr->percentage, 0.0, 100.0),
			 clampd(env->temp_c, -999.9, 999.9),
		     clampd(env->hum_pct, 0.0, 100.0));

	pos = append(buf, len, pos, "%s,%04X", simu_state(meta->drone),
		     (unsigned int)simu_flags(meta->flags, gps, imu, ldr, env));

	uint8_t cs = 0;
	for (size_t i = 1; i < pos && i < len; i++)
	{
		cs ^= (uint8_t)buf[i];
	}

	return append(buf, len, pos, "*%02X\r\n", (unsigned int)cs);
}

#include <stdio.h>
#include <string.h>
#include <zephyr/ztest.h>

#include "report.h"

static const struct gps_snapshot gps_spec = {
	.valid = true,
	.fix = 1,
	.sats = 8,
	.lat_udeg = 40389462,
	.lon_udeg = -3627416,
	.alt_m = 628.4f,
	.time = {.hour = 12, .min = 43, .sec = 58},
	.date = {.valid = true, .year = 2026, .month = 11, .day = 14},
};

static const struct imu_snapshot imu_spec = {
	.valid = true,
	.accel_ms2 = {.x = -0.12f, .y = 0.04f, .z = 9.81f},
	.gyro_dps = {.x = 0.5f, .y = -1.2f, .z = 0.1f},
	.att_deg = {.roll = 2.40f, .pitch = -1.10f, .yaw = 45.00f},
};

static const struct ldr_snapshot ldr_spec = {
	.valid = true,
	.percentage = 73,
};

static const struct temp_hum_snapshot env_spec = {
	.valid = true,
	.temp_c = 24.6f,
	.hum_pct = 45.2f,
};

static const struct gps_snapshot gps_invalid = {.valid = false};
static const struct imu_snapshot imu_invalid = {.valid = false};
static const struct ldr_snapshot ldr_invalid = {.valid = false};
static const struct temp_hum_snapshot env_invalid = {.valid = false};

ZTEST_SUITE(test_report, NULL, NULL, NULL, NULL, NULL);

ZTEST(test_report, test_spec_example)
{
	static const char expected[] =
		"MODE: TEST\n"
		"GPS: fix=1 sats=08 lat=+40.389462 lon=-003.627416 alt=+00628.4 m time=13:43:58\n"
		"IMU: ax=-000.12 m/s2 ay=+000.04 m/s2 az=+009.81 m/s2\n"
		"IMU: gx=+0000.5 deg/s gy=-0001.2 deg/s gz=+0000.1 deg/s\n"
		"ATT: roll=+002.40 deg pitch=-001.10 deg yaw=+045.00 deg\n"
		"LIGHT: 073.0 %\n"
		"ENV: temp=+024.6 C hum=045.2 %\n"
		"STATUS: FLYING\n";
	char buf[TEST_REPORT_MAX_LEN];

	size_t n = test_report_format(buf, sizeof(buf), "TEST", "FLYING", &gps_spec, &imu_spec, &ldr_spec, &env_spec);

	zassert_equal(n, strlen(expected));
	zassert_str_equal(buf, expected);
}

ZTEST(test_report, test_all_invalid)
{
	static const char expected[] =
		"MODE: TEST\n"
		"GPS: n/a\n"
		"IMU: n/a\n"
		"IMU: n/a\n"
		"ATT: n/a\n"
		"LIGHT: n/a\n"
		"ENV: n/a\n"
		"STATUS: IDLE\n";
	char buf[TEST_REPORT_MAX_LEN];

	test_report_format(buf, sizeof(buf), "TEST", "IDLE", &gps_invalid, &imu_invalid, &ldr_invalid,
			   &env_invalid);

	zassert_str_equal(buf, expected);
}

ZTEST(test_report, test_southern_western_hemisphere)
{
	struct gps_snapshot gps = gps_spec;
	char buf[TEST_REPORT_MAX_LEN];

	gps.lat_udeg = -33868820;
	gps.lon_udeg = 151209296;

	test_report_format(buf, sizeof(buf), "TEST", "IDLE", &gps, &imu_invalid, &ldr_invalid, &env_invalid);

	zassert_not_null(strstr(buf, "lat=-33.868820 lon=+151.209296 "));
}

ZTEST(test_report, test_truncation)
{
	char buf[32];
	char full[TEST_REPORT_MAX_LEN];

	size_t full_len = test_report_format(full, sizeof(full), "TEST", "IDLE", &gps_spec, &imu_spec, &ldr_spec,
					     &env_spec);
	size_t n = test_report_format(buf, sizeof(buf), "TEST", "IDLE", &gps_spec, &imu_spec, &ldr_spec,
				      &env_spec);

	zassert_equal(n, full_len);
	zassert_equal(strlen(buf), sizeof(buf) - 1);
	zassert_mem_equal(buf, full, sizeof(buf) - 1);
}

static void check_gps_time(uint16_t year, uint8_t month, uint8_t day, uint8_t hour_utc,
			   const char *expected_local)
{
	struct gps_snapshot gps = gps_spec;
	char buf[TEST_REPORT_MAX_LEN];
	char expected[16];

	gps.time.hour = hour_utc;
	gps.time.min = 0;
	gps.time.sec = 0;
	gps.date = (gps_date_t){.valid = true, .year = year, .month = month, .day = day};
	snprintf(expected, sizeof(expected), "time=%s\n", expected_local);

	test_report_format(buf, sizeof(buf), "TEST", "IDLE", &gps, &imu_invalid, &ldr_invalid,
			   &env_invalid);

	zassert_not_null(strstr(buf, expected), "buf: %s", buf);
}

ZTEST(test_report, test_winter_is_utc_plus_one)
{
	check_gps_time(2026, 1, 15, 12, "13:00:00");
}

ZTEST(test_report, test_summer_is_utc_plus_two)
{
	check_gps_time(2026, 7, 1, 12, "14:00:00");
}

ZTEST(test_report, test_summer_switch_march)
{
	/* 2026-03-29 is the last Sunday of March; the switch happens at 01:00 UTC. */
	check_gps_time(2026, 3, 29, 0, "01:00:00");
	check_gps_time(2026, 3, 29, 1, "03:00:00");
	check_gps_time(2026, 3, 28, 12, "13:00:00");
	check_gps_time(2026, 3, 30, 12, "14:00:00");
}

ZTEST(test_report, test_summer_switch_october)
{
	/* 2026-10-25 is the last Sunday of October; summer time ends at 01:00 UTC. */
	check_gps_time(2026, 10, 25, 0, "02:00:00");
	check_gps_time(2026, 10, 25, 1, "02:00:00");
	check_gps_time(2026, 10, 25, 2, "03:00:00");
	check_gps_time(2026, 10, 24, 12, "14:00:00");
	check_gps_time(2026, 10, 26, 12, "13:00:00");
}

ZTEST(test_report, test_hour_wraps_past_midnight)
{
	check_gps_time(2026, 1, 15, 23, "00:00:00");
}

ZTEST(test_report, test_time_without_date)
{
	struct gps_snapshot gps = gps_spec;
	char buf[TEST_REPORT_MAX_LEN];

	gps.date.valid = false;
	test_report_format(buf, sizeof(buf), "TEST", "IDLE", &gps, &imu_invalid, &ldr_invalid,
			   &env_invalid);

	zassert_not_null(strstr(buf, "alt=+00628.4 m time=n/a\n"));
}

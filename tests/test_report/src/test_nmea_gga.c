#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

#include "nmea_gga.h"
#include "report.h"

#define MAX_FIELDS 20

static const struct imu_snapshot imu_invalid = {.valid = false};
static const struct ldr_snapshot ldr_invalid = {.valid = false};
static const struct temp_hum_snapshot env_invalid = {.valid = false};

static char sentence[128];
static const char *argv[MAX_FIELDS];

static int split(const char *nmea)
{
	strncpy(sentence, nmea, sizeof(sentence) - 1);
	sentence[sizeof(sentence) - 1] = '\0';
	return nmea_split(sentence, argv, MAX_FIELDS);
}

static int split_and_parse(const char *nmea, struct gps_snapshot *out)
{
	int argc = split(nmea);

	zassert_true(argc > 0, "nmea_split failed: %d", argc);
	return nmea_gga_parse(argv, (uint8_t)argc, out);
}

static void parse_rmc_date(const char *nmea, gps_date_t *out)
{
	int argc = split(nmea);

	zassert_true(argc > 0, "nmea_split failed: %d", argc);
	zassert_ok(nmea_rmc_parse_date(argv, (uint8_t)argc, out));
}

static const char *gps_line(const struct gps_snapshot *gps, char *buf, size_t len)
{
	test_report_format(buf, len, "TEST", "IDLE", gps, &imu_invalid, &ldr_invalid, &env_invalid);

	char *start = strstr(buf, "GPS: ");
	zassert_not_null(start);
	char *end = strchr(start, '\n');
	zassert_not_null(end);
	*end = '\0';
	return start;
}

ZTEST_SUITE(nmea_gga, NULL, NULL, NULL, NULL, NULL);

ZTEST(nmea_gga, test_split_keeps_empty_fields)
{
	int argc = split("a,b,,c");

	zassert_equal(argc, 4);
	zassert_str_equal(argv[0], "a");
	zassert_str_equal(argv[1], "b");
	zassert_str_equal(argv[2], "");
	zassert_str_equal(argv[3], "c");
}

ZTEST(nmea_gga, test_split_gga_no_fix_field_count)
{
	int argc = split("$GPGGA,123519.000,,,,,0,00,,,M,,M,,*75");

	zassert_equal(argc, 15);
	zassert_str_equal(argv[0], "$GPGGA");
	zassert_str_equal(argv[1], "123519.000");
	zassert_str_equal(argv[2], "");
	zassert_str_equal(argv[6], "0");
	zassert_str_equal(argv[7], "00");
	zassert_str_equal(argv[10], "M");
}

ZTEST(nmea_gga, test_split_too_many_fields)
{
	strcpy(sentence, "a,b,c,d");

	zassert_equal(nmea_split(sentence, argv, 3), -EINVAL);
}

ZTEST(nmea_gga, test_parse_fix_north_west)
{
	struct gps_snapshot gps = {0};

	zassert_ok(split_and_parse(
		"$GPGGA,124358.000,4023.3677,N,00337.6450,W,1,08,0.9,628.4,M,51.3,M,,*49", &gps));

	zassert_equal(gps.fix, 1);
	zassert_equal(gps.sats, 8);
	zassert_equal(gps.lat_udeg, 40389462);
	zassert_equal(gps.lon_udeg, -3627417);
	zassert_within(gps.alt_m, 628.4f, 0.01f);
	zassert_equal(gps.time.hour, 12);
	zassert_equal(gps.time.min, 43);
	zassert_equal(gps.time.sec, 58);
}

ZTEST(nmea_gga, test_parse_fix_south_east)
{
	struct gps_snapshot gps = {0};

	zassert_ok(split_and_parse(
		"$GPGGA,000001.000,3352.1292,S,15112.5578,E,1,10,0.8,58.0,M,22.1,M,,*73", &gps));

	zassert_equal(gps.sats, 10);
	zassert_equal(gps.lat_udeg, -33868820);
	zassert_equal(gps.lon_udeg, 151209297);
	zassert_within(gps.alt_m, 58.0f, 0.01f);
}

ZTEST(nmea_gga, test_parse_rounds_to_nearest_udeg)
{
	struct gps_snapshot gps = {0};

	zassert_ok(split_and_parse(
		"$GPGGA,101010.000,4000.0001,N,00000.0001,E,1,04,1.2,-12.5,M,0.0,M,,*75", &gps));

	zassert_equal(gps.lat_udeg, 40000002);
	zassert_equal(gps.lon_udeg, 2);
	zassert_within(gps.alt_m, -12.5f, 0.01f);
}

ZTEST(nmea_gga, test_parse_no_fix)
{
	struct gps_snapshot gps = {0};

	zassert_ok(split_and_parse("$GPGGA,123519.000,,,,,0,00,,,M,,M,,*75", &gps));

	zassert_equal(gps.fix, 0);
	zassert_equal(gps.sats, 0);
	zassert_equal(gps.time.hour, 12);
	zassert_equal(gps.time.min, 35);
	zassert_equal(gps.time.sec, 19);
}

ZTEST(nmea_gga, test_parse_rejects_other_sentence)
{
	struct gps_snapshot gps = {0};

	zassert_equal(split_and_parse(
		"$GPRMC,124358.000,A,4023.3677,N,00337.6450,W,0.00,0.00,141126,,,A*74", &gps),
		-EINVAL);
}

ZTEST(nmea_gga, test_parse_rejects_too_few_fields)
{
	struct gps_snapshot gps = {0};

	zassert_equal(split_and_parse("$GPGGA,124358.000,4023.3677,N", &gps), -EINVAL);
}

ZTEST(nmea_gga, test_parse_rejects_minutes_out_of_range)
{
	struct gps_snapshot gps = {0};

	zassert_equal(split_and_parse(
		"$GPGGA,124358.000,4060.0000,N,00337.6450,W,1,08,0.9,628.4,M,51.3,M,,*4B", &gps),
		-EINVAL);
}

ZTEST(nmea_gga, test_parse_leaves_out_untouched_on_error)
{
	struct gps_snapshot gps = {.sats = 99, .lat_udeg = 123};

	zassert_equal(split_and_parse("$GPGGA,124358.000,4023.3677,N", &gps), -EINVAL);

	zassert_equal(gps.sats, 99);
	zassert_equal(gps.lat_udeg, 123);
}

ZTEST(nmea_gga, test_sentence_to_spec_line)
{
	struct gps_snapshot gps = {0};
	char buf[TEST_REPORT_MAX_LEN];

	zassert_ok(split_and_parse(
		"$GPGGA,124358.000,4023.3677,N,00337.6450,W,1,08,0.9,628.4,M,51.3,M,,*49", &gps));
	parse_rmc_date("$GPRMC,124358.000,A,4023.3677,N,00337.6450,W,0.00,0.00,141126,,,A*74", &gps.date);
	gps.valid = true;

	zassert_str_equal(gps_line(&gps, buf, sizeof(buf)),
			  "GPS: fix=1 sats=08 lat=+40.389462 lon=-003.627417 alt=+00628.4 m "
			  "time=13:43:58");
}

ZTEST(nmea_gga, test_no_fix_sentence_to_spec_line)
{
	struct gps_snapshot gps = {0};
	char buf[TEST_REPORT_MAX_LEN];

	zassert_ok(split_and_parse("$GPGGA,123519.000,,,,,0,00,,,M,,M,,*75", &gps));
	parse_rmc_date("$GPRMC,123519.000,V,,,,,,,141126,,,N*00", &gps.date);
	gps.valid = true;

	zassert_str_equal(gps_line(&gps, buf, sizeof(buf)),
			  "GPS: fix=0 sats=00 lat=n/a lon=n/a alt=n/a time=13:35:19");
}

ZTEST(nmea_gga, test_rmc_date)
{
	gps_date_t date = {0};

	parse_rmc_date("$GPRMC,124358.000,A,4023.3677,N,00337.6450,W,0.00,0.00,141126,,,A*74", &date);

	zassert_true(date.valid);
	zassert_equal(date.year, 2026);
	zassert_equal(date.month, 11);
	zassert_equal(date.day, 14);
}

ZTEST(nmea_gga, test_rmc_date_invalid)
{
	gps_date_t date = {.valid = true, .year = 2026, .month = 1, .day = 1};

	zassert_equal(split(
		"$GPRMC,124358.000,A,4023.3677,N,00337.6450,W,0.00,0.00,,,,A*74"), 13);
	zassert_equal(nmea_rmc_parse_date(argv, 13, &date), -EINVAL);
	zassert_false(date.valid);
}

ZTEST(nmea_gga, test_rmc_date_rejects_wrong_sentence)
{
	gps_date_t date = {0};

	zassert_equal(split(
		"$GPGGA,124358.000,4023.3677,N,00337.6450,W,1,08,0.9,628.4,M,51.3,M,,*49"), 15);
	zassert_equal(nmea_rmc_parse_date(argv, 15, &date), -EINVAL);
	zassert_false(date.valid);
}

ZTEST(nmea_gga, test_gga_keeps_date)
{
	struct gps_snapshot gps = {0};

	parse_rmc_date("$GPRMC,124358.000,A,4023.3677,N,00337.6450,W,0.00,0.00,141126,,,A*74", &gps.date);
	zassert_ok(split_and_parse(
		"$GPGGA,124358.000,4023.3677,N,00337.6450,W,1,08,0.9,628.4,M,51.3,M,,*49", &gps));

	zassert_true(gps.date.valid);
	zassert_equal(gps.date.day, 14);
	zassert_equal(gps.time.hour, 12);
}


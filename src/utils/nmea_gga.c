#include "nmea_gga.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define GGA_FIELD_COUNT 15
#define RMC_FIELD_COUNT 10

static int parse_digits(const char *s, size_t len, uint32_t *out)
{
	uint32_t value = 0;
	// Validate the length of the digit string. Must be between 1 and 9 digits (avoid overflowing).
	if (len == 0 || len > 9)
		return -EINVAL;
	for (size_t i = 0; i < len; i++)
	{
		// Validate that each character is a digit.
		if (s[i] < '0' || s[i] > '9')
			return -EINVAL;
		value = value * 10 + (uint32_t)(s[i] - '0');
	}
	*out = value;
	return 0;
}

static int parse_time(const char *field, gps_time_t *out)
{
	uint32_t hour;
	uint32_t min;
	uint32_t sec;
	// Expecting hhmmss format for time field
	if (strlen(field) < 6)
		return -EINVAL;
	if (parse_digits(field, 2, &hour) || parse_digits(field + 2, 2, &min) ||
		parse_digits(field + 4, 2, &sec))
		return -EINVAL;
	if (hour > 23 || min > 59 || sec > 59)
		return -EINVAL;

	out->hour = (uint8_t)hour;
	out->min = (uint8_t)min;
	out->sec = (uint8_t)sec;
	return 0;
}

static int parse_date(const char *field, gps_date_t *out)
{
	uint32_t day;
	uint32_t month;
	uint32_t year;
	// Expecting ddmmyy format for date field
	if (strlen(field) != 6)
		return -EINVAL;
	if (parse_digits(field, 2, &day) || parse_digits(field + 2, 2, &month) ||
		parse_digits(field + 4, 2, &year))
		return -EINVAL;
	if (day < 1 || day > 31 || month < 1 || month > 12)
		return -EINVAL;

	out->year = (uint16_t)(2000 + year);
	out->month = (uint8_t)month;
	out->day = (uint8_t)day;
	out->valid = true;
	return 0;
}

/* Converts ddmm.mmmm (deg_digits = 2) or dddmm.mmmm (deg_digits = 3) to microdegrees. */
static int parse_coord(const char *field, size_t deg_digits, uint32_t max_deg, int32_t *udeg)
{
	size_t len = strlen(field);
	size_t decimals_len;
	uint32_t deg;
	uint32_t min;
	uint32_t frac;
	/**
	 * Validate the coordinate format: must have at least deg_digits + 3 characters and a
	 * decimal point at the correct position.
	 */
	if (len < deg_digits + 3 || field[deg_digits + 2] != '.')
		return -EINVAL;
	decimals_len = len - (deg_digits + 3);
	// Validate the number of decimal places: must be between 1 and 6.
	if (decimals_len == 0 || decimals_len > 6)
		return -EINVAL;
	if (parse_digits(field, deg_digits, &deg) ||
		parse_digits(field + deg_digits, 2, &min) ||
		parse_digits(field + deg_digits + 3, decimals_len, &frac))
		return -EINVAL;
	// Validate that degrees and minutes are within acceptable ranges.
	if (deg > max_deg || min > 59)
		return -EINVAL;
	// Scale the fractional part to 6 decimal places if necessary.
	for (size_t i = decimals_len; i < 6; i++)
		frac *= 10;

	// Convert minutes and fractional minutes to microdegrees. Add 30 for rounding before dividing by 60.
	uint32_t umin = min * 1000000 + frac;
	*udeg = (int32_t)(deg * 1000000 + (umin + 30) / 60);
	return 0;
}

static int parse_alt(const char *field, float *out)
{
	char *end;
	char first = field[0];
	float value;

	// Check that the first character is valid for a float number. (digit, sign, or a decimal point).
	if (!((first >= '0' && first <= '9') || first == '-' || first == '+' || first == '.'))
		return -EINVAL;

	value = strtof(field, &end);
	// If end points to the start of the string or not at the null terminator, it's an error.
	if (end == field || *end != '\0')
		return -EINVAL;

	*out = value;
	return 0;
}

int nmea_split(char *sentence, const char **argv, size_t max)
{
	if (sentence == NULL || argv == NULL || max == 0)
		return -EINVAL;

	size_t argc = 0;
	char *field = sentence;
	char *comma;
	// Split the sentence into fields separated by commas and save pointers in argv array.
	do
	{
		if (argc == max)
			return -EINVAL;
		argv[argc++] = field;
		comma = strchr(field, ',');
		if (comma != NULL)
		{
			*comma = '\0';
			field = comma + 1;
		}
	} while (comma != NULL);

	return (int)argc;
}

int nmea_gga_parse(const char **argv, uint8_t argc, struct gps_snapshot *out)
{
	struct gps_snapshot parsed = {0};
	uint32_t fix;
	uint32_t sats;

	if (argv == NULL || out == NULL)
		return -EINVAL;
	// Check that the sentence is GGA and has the expected number of fields.
	if (argc < GGA_FIELD_COUNT || strlen(argv[0]) != 6 || strcmp(argv[0] + 3, "GGA") != 0)
		return -EINVAL;
	// Parse the time field.
	if (parse_time(argv[1], &parsed.time) != 0)
		return -EINVAL;
	// Parse the fix quality.
	if (parse_digits(argv[6], strlen(argv[6]), &fix) != 0 || fix > 8)
		return -EINVAL;
	// Parse the number of satellites.
	if (parse_digits(argv[7], strlen(argv[7]), &sats) != 0 || sats > 99)
		return -EINVAL;

	parsed.fix = (uint8_t)fix;
	parsed.sats = (uint8_t)sats;
	// If there is a valid fix, parse latitude, longitude, and altitude.
	if (fix != 0)
	{
		int32_t lat;
		int32_t lon;
		float alt;

		if (parse_coord(argv[2], 2, 90, &lat) != 0 ||
			parse_coord(argv[4], 3, 180, &lon) != 0 ||
			parse_alt(argv[9], &alt) != 0)
			return -EINVAL;
		// Parse the hemisphere indicators.
		if (strcmp(argv[3], "S") == 0)
			lat = -lat;
		else if (strcmp(argv[3], "N") != 0)
			return -EINVAL;
		if (strcmp(argv[5], "W") == 0)
			lon = -lon;
		else if (strcmp(argv[5], "E") != 0)
			return -EINVAL;

		parsed.lat_udeg = lat;
		parsed.lon_udeg = lon;
		parsed.alt_m = alt;
	}

	// The date comes from RMC, so keep the one already stored.
	parsed.date = out->date;
	*out = parsed;
	return 0;
}

int nmea_rmc_parse_date(const char **argv, uint8_t argc, gps_date_t *out)
{
	gps_date_t parsed;

	if (argv == NULL || out == NULL)
		return -EINVAL;
	// Check that the sentence is RMC and has the expected number of fields.
	if (argc < RMC_FIELD_COUNT || strlen(argv[0]) != 6 || strcmp(argv[0] + 3, "RMC") != 0)
	{
		out->valid = false;
		return -EINVAL;
	}
	// The date is the 9th field (ddmmyy).
	if (parse_date(argv[9], &parsed) != 0)
	{
		out->valid = false;
		return -EINVAL;
	}

	*out = parsed;
	return 0;
}

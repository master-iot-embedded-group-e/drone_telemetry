#include "nmea_gga.h"

#include <errno.h>

int nmea_split(char *sentence, const char **argv, size_t max)
{
	if (NULL == sentence || NULL == argv || 0 == max)
	{
		return -EINVAL;
	}

	return -ENOSYS;
}

int nmea_gga_parse(const char **argv, uint16_t argc, struct gps_snapshot *out)
{
	if (NULL == argv || NULL == out)
	{
		return -EINVAL;
	}

	return -ENOSYS;
}

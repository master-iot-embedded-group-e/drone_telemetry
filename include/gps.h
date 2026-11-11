#ifndef GPS_H
#define GPS_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
	uint8_t hour;
	uint8_t min;
	uint8_t sec;
} gps_time_t;

struct gps_snapshot
{
	bool valid;
	int64_t uptime_ms;
	uint8_t fix;
	uint8_t sats;
	int32_t lat_udeg;
	int32_t lon_udeg;
	float alt_m;
	gps_time_t time;
};

void gps_snapshot_get(struct gps_snapshot *out);

#endif /* GPS_H */

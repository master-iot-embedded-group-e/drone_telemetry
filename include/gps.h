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

typedef struct
{
	bool valid;
	uint16_t year;
	uint8_t month;
	uint8_t day;
} gps_date_t;

typedef enum {
	UR_1Hz = 1,
	UR_2Hz = 2,
	UR_5Hz = 5,
	UR_10Hz = 10
}gps_update_rate_hz_t ;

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
	gps_date_t date;
};

void gps_snapshot_get(struct gps_snapshot *out);
int gps_set_update_rate_hz(gps_update_rate_hz_t update_rate);

#endif /* GPS_H */

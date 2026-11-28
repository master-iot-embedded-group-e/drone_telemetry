#ifndef NMEA_GGA_H
#define NMEA_GGA_H

#include <stddef.h>
#include <stdint.h>
#include "gps.h"

int nmea_split(char *sentence, const char **argv, size_t max);
int nmea_gga_parse(const char **argv, uint8_t argc, struct gps_snapshot *out);
int nmea_rmc_parse_date(const char **argv, uint8_t argc, gps_date_t *out);

#endif /* NMEA_GGA_H */

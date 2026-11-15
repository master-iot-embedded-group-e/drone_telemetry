#ifndef NMEA_GGA_H
#define NMEA_GGA_H

#include <stddef.h>
#include <stdint.h>
#include "gps.h"

int nmea_split(char *sentence, const char **argv, size_t max);
int nmea_gga_parse(const char **argv, uint16_t argc, struct gps_snapshot *out);

#endif /* NMEA_GGA_H */

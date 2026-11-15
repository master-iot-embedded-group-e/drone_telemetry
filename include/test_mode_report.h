#ifndef TEST_MODE_REPORT_H
#define TEST_MODE_REPORT_H

#include <stddef.h>
#include "gps.h"
#include "imu.h"
#include "ldr.h"
#include "temp_hum.h"

#define NORMAL_REPORT_PERIOD_MS 5000
#define TEST_REPORT_PERIOD_MS 2000
#define SIMU_REPORT_PERIOD_MS 100
#define TEST_REPORT_MAX_LEN 512

size_t test_report_format(
	char *buf,
	size_t len,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env);

#endif /* TEST_MODE_REPORT_H */

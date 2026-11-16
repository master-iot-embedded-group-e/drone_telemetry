#ifndef REPORT_H
#define REPORT_H

#include <stddef.h>
#include <stdint.h>
#include <zephyr/sys/util.h>
#include "gps.h"
#include "imu.h"
#include "ldr.h"
#include "temp_hum.h"
#include "control.h"

#define TEST_REPORT_MAX_LEN 512

/* $SIMU1 frame length including "\r\n"; the buffer needs one more byte for the NUL. */
#define SIMU_FRAME_LEN 221
#define SIMU_FRAME_BUF_LEN (SIMU_FRAME_LEN + 1)

#define SIMU_FLAG_IMU_INVALID BIT(0)
#define SIMU_FLAG_GPS_INVALID BIT(1)
#define SIMU_FLAG_LDR_INVALID BIT(2)
#define SIMU_FLAG_ENV_INVALID BIT(3)
#define SIMU_FLAG_IMPACT BIT(4)
#define SIMU_FLAG_CALIBRATION BIT(5)
#define SIMU_FLAG_INERTIAL_ONLY BIT(6)
#define SIMU_FLAG_YAW_UNRELIABLE BIT(7)
#define SIMU_FLAGS_DEFINED 0x00FFU

/* What the frame needs besides the sensor snapshots. */
struct simu_meta
{
	uint16_t seq;
	uint32_t tms;
	Drone_State_t drone;
	/* Local position (m) and velocity (m/s) from inertial integration. */
	float x, y, z;
	float vx, vy, vz;
	/* Flags only the caller knows (impact, calibration, inertial only, yaw).
	 * Bits 0-3 are derived here from the snapshots' valid fields. */
	uint16_t flags;
};

size_t test_report_format(
	char *buf,
	size_t len,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env);

/* Write one $SIMU1 frame ("\r\n" included). Returns the frame length, which is
 * SIMU_FRAME_LEN; a return value >= len means buf was too small and the
 * frame is truncated. */
size_t simu_report_format(
	char *buf,
	size_t len,
	const struct simu_meta *meta,
	const struct gps_snapshot *gps,
	const struct imu_snapshot *imu,
	const struct ldr_snapshot *ldr,
	const struct temp_hum_snapshot *env);

#endif /* REPORT_H */

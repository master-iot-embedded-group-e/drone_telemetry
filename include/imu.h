#ifndef IMU_h
#define IMU_h

#include <stdint.h>
#include <stdbool.h>

typedef struct 
{
	float x;
	float y;
	float z;
} accel_ms2_t;

typedef struct 
{
	float x;
	float y;
	float z;
} gyro_dps_t;

typedef struct
{
	float x;
	float y;
	float z;
} pos_m_t;

typedef struct
{
	float x;
	float y;
	float z;
} vel_ms_t;

typedef struct 
{
	float pitch;
	float roll;
	float yaw;
} att_deg_t;

struct imu_snapshot
{
	bool valid;
	int64_t uptime_ms;
	accel_ms2_t accel_ms2;
	gyro_dps_t gyro_dps;
	float acc_norm_ms2;
	float rate_norm_dps;
	att_deg_t att_deg;
	pos_m_t pos_m;
	vel_ms_t vel_ms;
	bool calibrated;
};

int imu_init(void);

void imu_snapshot_get(struct imu_snapshot *out);

#endif /* IMU_H */

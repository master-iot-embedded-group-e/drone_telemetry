#ifndef CONTROL_H
#define CONTROL_H

#include <stdbool.h>
#include <stdint.h>
#include "interface.h"
#include "rgb.h"

#define FSM_INITIAL_STATE TEST

#define NORMAL_REPORT_PERIOD_MS 5000
#define TEST_REPORT_PERIOD_MS 2000
#define SIMU_REPORT_PERIOD_MS 100
#define NORMAL_STATS_WINDOW_MS 30000

typedef enum
{
	TEST = 1U,
	NORMAL = 2U,
	SIMU = 3U,
	//ADVANCED = 8U // Disabled for now
} Fsm_t;

typedef enum
{
	IDLE = 1U,
	FLYING = 2U,
	PROBLEM = 3U,
} Drone_State_t;

typedef struct {
	bool crash; // impact or free fall, held until the drone is at rest
	uint16_t active_n;
	uint16_t inactive_n;
	uint16_t freefall_n;
	uint16_t tilted_n;
	uint16_t invalid_n;
	uint16_t env_invalid_n;
	uint16_t gps_invalid_n;
	Drone_State_t state;
} Drone_t;

typedef struct {
	float sum;
	float min;
	float max;
	uint32_t n;
} Stat_t;

typedef struct {
	Stat_t acc;
	Stat_t rate;
	Stat_t light;
	Stat_t temp;
	Stat_t hum;
	uint8_t ticks;
} Stats_t;

typedef struct {
	Fsm_t state;
	Drone_t drone;
	Stats_t stats;
	uint32_t event_bits;
	uint32_t loop_period;
} Control_t;

extern const char *state_string[5];

void fsm(Control_t *control);

#endif /* CONTROL_H */

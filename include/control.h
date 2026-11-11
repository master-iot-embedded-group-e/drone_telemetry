#ifndef CONTROL_H
#define CONTROL_H

#include <stdbool.h>
#include <stdint.h>
#include "interface.h"

#define FSM_INITIAL_STATE TEST

typedef enum
{
	TEST = 1U,
	NORMAL = 2U,
	SIMU = 3U,
	//ADVANCED = 8U // Disabled for now
} Fsm_t;

typedef struct
{
	bool blue;
	bool red;
	bool green;
} rgb_t;

extern const char *state_string[5];

void fsm(Fsm_t *state, uint8_t brightness, rgb_t *last_rgb, uint32_t button_event);

#endif /* CONTROL_H */

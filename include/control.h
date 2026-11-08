#ifndef CONTROL_H
#define CONTROL_H

#include <stdbool.h>
#include "interface.h"

typedef enum
{
	TEST = 1U,
	NORMAL = 2U,
	SIMU = 4U,
	//ADVANCED = 8U // Disabled for now
} Fsm_t;

typedef struct
{
	bool blue;
	bool red;
	bool green;
} rgb_t;

extern const char *state_string[4];

void fsm(Fsm_t *state, ldr_t *ldr, rgb_t *last_rgb);

#endif /* CONTROL_H */

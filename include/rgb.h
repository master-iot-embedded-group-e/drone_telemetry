#ifndef RGB_H
#define RGB_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
	bool blue;
	bool red;
	bool green;
} rgb_t;

int rgb_init(void);
int red_on(void);
int red_off(void);
int green_on(void);
int green_off(void);
int blue_on(void);
int blue_off(void);

/* Drive the three channels at once. Returns the first error, 0 on success. */
int rgb_set(rgb_t color);

/* Drive the LED only if color differs from the last colour set. */
int rgb_set_color(rgb_t color);

int rgb_blink(rgb_t color, uint32_t period_ms, uint32_t duration_ms);

#endif /* RGB_H */

#ifndef LDR_H
#define LDR_H

#include <stdint.h>
#include <stdbool.h>

struct ldr_snapshot
{
	bool valid;
	int64_t uptime_ms;
	uint8_t percentage;
};

int ldr_init(void);
int ldr_read(uint8_t *percentage);
void ldr_snapshot_get(struct ldr_snapshot *out);

#endif /* LDR_H */

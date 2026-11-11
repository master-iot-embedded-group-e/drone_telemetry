#ifndef TEMP_HUM_H
#define TEMP_HUM_H

#include <stdint.h>
#include <stdbool.h>

struct temp_hum_snapshot
{
	bool valid;
	int64_t uptime_ms;
	float temp_c;
	float hum_pct;
};

int temp_hum_init(void);
int temp_hum_read(void);
void temp_hum_snapshot_get(struct temp_hum_snapshot *out);

#endif /* TEMP_HUM_H */

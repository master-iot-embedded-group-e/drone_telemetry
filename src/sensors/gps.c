#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include <zephyr/drivers/sensor.h>
#include "pa6h.h"

#define STACK_SIZE 1024
#define PRIORITY 7
#define LDR_PERIOD_MS 2000

LOG_MODULE_REGISTER(gps, SENSORS_LOG_LEVEL);

int gps_thread(void)
{
	const struct device *gps = DEVICE_DT_GET_ONE(adafruit_pa6h);
	pa6h_nmea_sentence sentence;

	if (!device_is_ready(gps)) {
		LOG_ERR("PA6H device not ready\n");
		return 0;
	}
	k_sleep(K_MSEC(1000));
	configure_gps(gps);

	LOG_INF("PA6H ready; forwarding raw NMEA sentences\n");
	while (true) {
		int err = pa6h_read_sentence(gps, &sentence, K_MSEC(1200));

		if (err == 0) {
			if (strncmp(sentence + 3, "GGA", 3) == 0) {
				LOG_DBG("%s", sentence);
			} else if (strncmp(sentence, "$PMTK", 5) != 0) {
				LOG_WRN("Unexpected sentence, reconfiguring PA6H");
				configure_gps(gps);
			}
		} else {
			if (err != -EAGAIN) {
				LOG_ERR("Could not read NMEA sentence: %d", err);
			}
			gps_snapshot_set(false, NULL);
		}
	}
}

// Register and start the gps thread automatically using Zephyr's macro.
K_THREAD_DEFINE(gps_thread_id, STACK_SIZE, gps_thread,
				NULL, NULL, NULL, PRIORITY, 0, 0);
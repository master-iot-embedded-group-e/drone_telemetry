#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "interface.h"
#include "ldr.h"
#include "button.h"
#include <zephyr/drivers/sensor.h>
#include "pa6h.h"

#define STACK_SIZE 1024
#define PRIORITY 7
#define LDR_PERIOD_MS 2000

LOG_MODULE_REGISTER(gps, LOG_LEVEL_INF);

int gps_thread(void)
{
	const struct device *gps = DEVICE_DT_GET_ONE(adafruit_pa6h);
	struct pa6h_nmea_sentence sentence;

	if (!device_is_ready(gps)) {
		LOG_ERR("PA6H device not ready\n");
		return 0;
	}
    // get GGA NMEA statements only
	pa6h_send_command(gps, PMTK_SET_NMEA_OUTPUT_GGA);
    // configure message frequency to 1 Hz
    pa6h_send_command(gps, PMTK_SET_NMEA_UPDATE_1HZ);

	LOG_INF("PA6H ready; forwarding raw NMEA sentences\n");
	while (true) {
		int err = pa6h_read_sentence(gps, &sentence);

		if (err == 0) {
			LOG_INF("%s", sentence.data);
		} else if (err != -EAGAIN) {
			LOG_ERR("Could not read NMEA sentence: %d", err);
		}
        k_sleep(K_MSEC(1000));
	}

	return 0;
}

// Register and start the gps thread automatically using Zephyr's macro.
K_THREAD_DEFINE(gps_thread_id, STACK_SIZE, gps_thread,
				NULL, NULL, NULL, PRIORITY, 0, 0);
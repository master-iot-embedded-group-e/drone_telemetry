#include "gps.h"
#include "interface.h"
#include "nmea_gga.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/sensor.h>
#include "pa6h.h"

#include <string.h>

#define STACK_SIZE 1024
#define PRIORITY 7
#define INITIAL_UPDATE_RATE UR_1Hz
#define MAX_FIELDS 20

LOG_MODULE_REGISTER(gps, APP_LOG_LEVEL);

static struct gps_snapshot snapshot;
static K_MUTEX_DEFINE(snapshot_lock);
static K_MUTEX_DEFINE(update_rate_lock);

static const struct device *gps = DEVICE_DT_GET_ONE(adafruit_pa6h);
static gps_update_rate_hz_t _update_rate = INITIAL_UPDATE_RATE;

void gps_snapshot_get(struct gps_snapshot *out)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	*out = snapshot;
	k_mutex_unlock(&snapshot_lock);
}

static void gps_snapshot_set(bool valid, const struct gps_snapshot *data)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	if (NULL != data)
		snapshot = *data;
	snapshot.valid = valid;
	k_mutex_unlock(&snapshot_lock);
}

static void gps_snapshot_set_date(const gps_date_t *date)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	snapshot.date = *date;
	k_mutex_unlock(&snapshot_lock);
}

static void _set_update_rate_hz(gps_update_rate_hz_t update_rate)
{
	const char *update_rate_string;
	switch (update_rate)
	{
	case UR_1Hz:
		update_rate_string = PMTK_SET_NMEA_UPDATE_1HZ;
		break;
	case UR_2Hz:
		update_rate_string = PMTK_SET_NMEA_UPDATE_2HZ;
		break;
	case UR_5Hz:
		update_rate_string = PMTK_SET_NMEA_UPDATE_5HZ;
		break;
	case UR_10Hz:
		update_rate_string = PMTK_SET_NMEA_UPDATE_10HZ;
		break;
	default:
		update_rate_string = NULL;
		break;
	}
	if (NULL != update_rate_string)
		pa6h_send_command(gps, update_rate_string);
}

static void configure_gps(gps_update_rate_hz_t update_rate)
{
	// get GGA + RMC NMEA statements only
	pa6h_send_command(gps, PMTK_SET_NMEA_OUTPUT_RMC_GGA);
	// configure message frequency
	_set_update_rate_hz(update_rate);
}

int gps_set_update_rate_hz(gps_update_rate_hz_t update_rate)
{
	k_mutex_lock(&update_rate_lock, K_FOREVER);
	_update_rate = update_rate;
	k_mutex_unlock(&update_rate_lock);
	return 0;
}

int gps_thread(void)
{
	pa6h_nmea_sentence sentence;
	gps_update_rate_hz_t update_rate = INITIAL_UPDATE_RATE;
	int err = 0;

	if (!device_is_ready(gps))
	{
		LOG_ERR("PA6H device not ready");
		return 0;
	}
	k_sleep(K_MSEC(1000));
	// get GGA NMEA statements only
	configure_gps(update_rate);

	LOG_INF("PA6H ready; forwarding raw NMEA sentences");
	while (true)
	{
		k_mutex_lock(&update_rate_lock, K_FOREVER);
		if (update_rate != _update_rate)
		{
			_set_update_rate_hz(_update_rate);
			update_rate = _update_rate;
		}
		k_mutex_unlock(&update_rate_lock);
		err = pa6h_read_sentence(gps, &sentence, K_MSEC(1200));

		if (err == 0)
		{
			if (strncmp(sentence + 3, "GGA", 3) == 0)
			{
				LOG_INF("%s", sentence);
				const char *argv[MAX_FIELDS];
				int argc = nmea_split(sentence, argv, MAX_FIELDS);
				if (argc < 0)
				{
					LOG_WRN("NMEA split failed: %d", argc);
					gps_snapshot_set(false, &snapshot);
				}
				else
				{
					int parse_result = nmea_gga_parse(argv, (uint8_t)argc, &snapshot);
					if (parse_result != 0)
						LOG_WRN("GGA parse failed: %d", parse_result);
					gps_snapshot_set(parse_result == 0, &snapshot);
				}
			}
			else if (strncmp(sentence + 3, "RMC", 3) == 0)
			{
				LOG_INF("%s", sentence);
				const char *argv[MAX_FIELDS];
				gps_date_t date = {0};
				int argc = nmea_split(sentence, argv, MAX_FIELDS);
				if (argc >= 0)
					nmea_rmc_parse_date(argv, (uint8_t)argc, &date);
				gps_snapshot_set_date(&date);
			}
			else if (strncmp(sentence, "$PMTK", 5) != 0)
			{
				LOG_WRN("Unexpected sentence, reconfiguring PA6H");
				configure_gps(update_rate);
			}
		}
		else
		{
			gps_snapshot_set(false, NULL);
			if (err != -EAGAIN)
			{
				LOG_ERR("Could not read NMEA sentence: %d", err);
			}
		}
	}
}

// Register and start the gps thread automatically using Zephyr's macro.
K_THREAD_DEFINE(gps_thread_id, STACK_SIZE, gps_thread,
				NULL, NULL, NULL, PRIORITY, 0, 0);

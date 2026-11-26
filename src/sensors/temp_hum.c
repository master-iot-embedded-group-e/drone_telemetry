#include "temp_hum.h"
#include "interface.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/sensor.h>

LOG_MODULE_REGISTER(temp_hum, APP_LOG_LEVEL);

static const struct device *const si7021 = DEVICE_DT_GET_ONE(adafruit_si7021);

static struct temp_hum_snapshot snapshot;
static K_MUTEX_DEFINE(snapshot_lock);

void temp_hum_snapshot_get(struct temp_hum_snapshot *out)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	*out = snapshot;
	k_mutex_unlock(&snapshot_lock);
}

static void temp_hum_snapshot_set(
	bool valid,
	int64_t *uptime_ms,
	float *temp_c,
	float *hum_pct)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	snapshot.valid = valid;
	if (NULL != uptime_ms) snapshot.uptime_ms = *uptime_ms;
	if (NULL != temp_c) snapshot.temp_c = *temp_c;
	if (NULL != hum_pct) snapshot.hum_pct = *hum_pct;
	k_mutex_unlock(&snapshot_lock);
}

int temp_hum_init(void)
{
	if (!device_is_ready(si7021))
	{
		LOG_ERR("si7021 not ready");
		return -ENODEV;
	}

	LOG_INF("init");
	return 0;
}

static int temp_hum_reinit(void)
{
	int err = device_deinit(si7021);

	if (err == 0)
	{
		err = device_init(si7021);
	}
	LOG_WRN("re-init: %d", err);
	return err;
}

int temp_hum_read(void)
{
	struct sensor_value temp;
	struct sensor_value hum;

	int err = sensor_sample_fetch(si7021);
	if (err < 0)
	{
		LOG_ERR("fetch failed: %d", err);
		temp_hum_snapshot_set(false, NULL, NULL, NULL);
		temp_hum_reinit();
		return err;
	}

	err = sensor_channel_get(si7021, SENSOR_CHAN_AMBIENT_TEMP, &temp);
	if (err < 0)
	{
		LOG_ERR("could not get temperature: %d", err);
		temp_hum_snapshot_set(false, NULL, NULL, NULL);
		return err;
	}

	err = sensor_channel_get(si7021, SENSOR_CHAN_HUMIDITY, &hum);
	if (err < 0)
	{
		LOG_ERR("could not get humidity: %d", err);
		temp_hum_snapshot_set(false, NULL, NULL, NULL);
		return err;
	}

	int64_t uptime_ms = k_ticks_to_ms_floor64(k_uptime_ticks());
	float temp_c = sensor_value_to_float(&temp);
	float hum_pct = sensor_value_to_float(&hum);
	LOG_DBG("temp: %.1f C hum: %.1f %%", (double)temp_c, (double)hum_pct);

	temp_hum_snapshot_set(
		true,
		&uptime_ms,
		&temp_c,
		&hum_pct);
	return 0;
}

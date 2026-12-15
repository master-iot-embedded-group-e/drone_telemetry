// Primero el propio header: así el compilador comprueba que las definiciones
// de este fichero coinciden con las declaraciones públicas.
#include "ldr.h"
#include "gpio.h"
#include "interface.h"

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/pm/device_runtime.h>
#include <errno.h>
#include <zephyr/drivers/gpio.h>

#define ADC_RESOLUTION 12

/*
 * Define whether the LDR should always remain powered on or not
 * (1 = always on for debugging purposes, 0 = power off after each read)
 */
#define LDR_ALWAYS_ON 0

#define LDR_DARK_RAW DT_PROP_OR(DT_PATH(zephyr_user), ldr_dark_raw, 0)
#define LDR_BRIGHT_RAW DT_PROP_OR(DT_PATH(zephyr_user), ldr_bright_raw, (1 << ADC_RESOLUTION) - 1)

LOG_MODULE_REGISTER(ldr, APP_LOG_LEVEL);

// Shared with readers only through imu_snapshot_get().
static struct ldr_snapshot snapshot = {.calibrated = DT_NODE_HAS_PROP(DT_PATH(zephyr_user), ldr_dark_raw)};
static K_MUTEX_DEFINE(snapshot_lock);

static const struct adc_dt_spec ldr =
    ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), ldr);
static const struct gpio_dt_spec ldr_power =
    GPIO_DT_SPEC_GET(DT_ALIAS(ldrpower), gpios);

static int ldr_power_on(void)
{
    int ret = gpio_power_on(&ldr_power);
    if (ret < 0)
    {
        LOG_ERR("could not activate LDR power: %d", ret);
        return ret;
    }
    // Wait for the voltage to stabilize before reading.
    k_busy_wait(1000);
    // Ensure the ADC is active before attempting to read from it.
    ret = pm_device_runtime_get(ldr.dev);
    if (ret < 0)
    {
        LOG_ERR("could not reactivate ADC: %d", ret);
        // Turn off the LDR power if the ADC could not be reactivated.
        gpio_power_off(&ldr_power);
        return ret;
    }
    return 0;
}

static int ldr_power_off(void)
{
    // Release the ADC device before turning off the LDR power.
    int ret = pm_device_runtime_put(ldr.dev);
    if (ret < 0)
    {
        LOG_ERR("could not release ADC: %d", ret);
        return ret;
    }
#if LDR_ALWAYS_ON
    LOG_DBG("LDR power kept on (LDR_ALWAYS_ON)");
#else
    // Turn off the LDR power.
    ret = gpio_power_off(&ldr_power);
    if (ret < 0)
    {
        LOG_ERR("could not deactivate LDR power: %d", ret);
        return ret;
    }
#endif
    return 0;
}

int ldr_init(void)
{
    int ret;
    // Initialize the GPIO that powers the LDR.
    ret = gpio_output_init(&ldr_power);
    if (ret < 0)
        return ret;

    if (!adc_is_ready_dt(&ldr))
    {
        LOG_ERR("ADC not ready");
        return -1;
    }

    // Set up the ADC channel while the ADC is active.
    ret = adc_channel_setup_dt(&ldr);
    if (ret < 0)
    {
        LOG_ERR("could not configure ADC: %d", ret);
        return ret;
    }

    // Enable Runtime PM for the ADC device.
    ret = pm_device_runtime_enable(ldr.dev);
    if (ret < 0)
    {
        LOG_ERR("could not enable Runtime PM: %d", ret);
        return ret;
    }

    LOG_INF("init");
    return 0;
}

static int32_t raw_to_percentage(uint16_t raw)
{
    return ((int32_t)raw - LDR_DARK_RAW) * 100 / (LDR_BRIGHT_RAW - LDR_DARK_RAW);
}

void ldr_snapshot_get(struct ldr_snapshot *out)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	*out = snapshot;
	k_mutex_unlock(&snapshot_lock);
}

static void ldr_snapshot_set(
	bool valid,
	int64_t *uptime_ms,
    uint8_t *percentage,
    bool out_of_range)
{
	k_mutex_lock(&snapshot_lock, K_FOREVER);
	snapshot.valid = valid;
	if (NULL != uptime_ms) snapshot.uptime_ms = *uptime_ms;
	if (NULL != percentage) snapshot.percentage = *percentage;
	snapshot.out_of_range = out_of_range;
	k_mutex_unlock(&snapshot_lock);
}

int ldr_read(void)
{
    int64_t uptime_ms = k_ticks_to_ms_floor64(k_uptime_ticks());

    int ret = ldr_power_on();
    if (ret < 0)
    {
        LOG_ERR("could not turn on LDR power: %d", ret);
        ldr_snapshot_set(false, &uptime_ms, NULL, false);
        return ret;
    }

    uint16_t sample;
    struct adc_sequence sequence = {
        .buffer = &sample,
        .buffer_size = sizeof(sample),
        .resolution = ADC_RESOLUTION,
    };
    ret = adc_sequence_init_dt(&ldr, &sequence);
    if (ret < 0)
    {
        LOG_ERR("could not initialize sequence: %d", ret);
    }
    else
    {
        ret = adc_read_dt(&ldr, &sequence);
        if (ret < 0)
        {
            LOG_ERR("ADC read failed: %d", ret);
        }
    }

    int ret_off = ldr_power_off();
    if (ret_off < 0)
    {
        LOG_ERR("could not turn off LDR power: %d", ret_off);
    }
    if (ret >= 0)
        ret = ret_off;
    if (ret < 0)
    {
        ldr_snapshot_set(false, &uptime_ms, NULL, false);
        return ret;
    }

    int32_t pct = raw_to_percentage(sample);
    uint8_t percentage = CLAMP(pct, 0, 100);

    ldr_snapshot_set(true, &uptime_ms, &percentage, pct != percentage);

    LOG_DBG("raw %u -> %u %%", sample, percentage);

    return 0;
}

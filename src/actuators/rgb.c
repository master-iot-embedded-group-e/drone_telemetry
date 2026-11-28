// Primero el propio header: así el compilador comprueba que las definiciones
// de este fichero coinciden con las declaraciones públicas.
#include "rgb.h"

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include "gpio.h"
#include "interface.h"

LOG_MODULE_REGISTER(rgb, APP_LOG_LEVEL);

static rgb_t last_rgb;

static void blink_handler(struct k_work *work);

static K_MUTEX_DEFINE(rgb_lock);
static K_WORK_DELAYABLE_DEFINE(blink_work, blink_handler);
static bool blinking;
static bool blink_phase;
static rgb_t blink_color;
static uint32_t blink_half_ms;
static int64_t blink_end_ms;

static const struct gpio_dt_spec red =
    GPIO_DT_SPEC_GET(DT_ALIAS(red), gpios);
static const struct gpio_dt_spec green =
    GPIO_DT_SPEC_GET(DT_ALIAS(green), gpios);
static const struct gpio_dt_spec blue =
    GPIO_DT_SPEC_GET(DT_ALIAS(blue), gpios);

int rgb_init(void)
{
    int ret;
    ret = gpio_output_init(&red);
    if (ret < 0)
        return ret;

    ret = gpio_output_init(&green);
    if (ret < 0)
        return ret;

    ret = gpio_output_init(&blue);
    if (ret < 0)
        return ret;

    return 0;
}

int red_on(void)
{
    return gpio_power_on(&red);
}

int red_off(void)
{
    return gpio_power_off(&red);
}

int green_on(void)
{
    return gpio_power_on(&green);
}

int green_off(void)
{
    return gpio_power_off(&green);
}

int blue_on(void)
{
    return gpio_power_on(&blue);
}

int blue_off(void)
{
    return gpio_power_off(&blue);
}

int rgb_set(rgb_t color)
{
    // A GPIO write is a register access (microseconds, never blocks), so the
    // caller can drive the LED directly instead of handing it to a thread.
    int ret = color.red ? red_on() : red_off();
    if (ret < 0)
        return ret;

    ret = color.green ? green_on() : green_off();
    if (ret < 0)
        return ret;

    return color.blue ? blue_on() : blue_off();
}

static bool rgb_equal(const rgb_t *a, const rgb_t *b)
{
    return a->red == b->red && a->green == b->green && a->blue == b->blue;
}

int rgb_set_color(rgb_t color)
{
    int err = 0;

    k_mutex_lock(&rgb_lock, K_FOREVER);
    if (blinking)
    {
        last_rgb = color;
    }
    // fsm() runs on every LDR sample (2 s): only touch the GPIOs when the
    // colour actually changes.
    else if (!rgb_equal(&color, &last_rgb))
    {
        err = rgb_set(color);
        if (err < 0)
        {
            // last_rgb is kept, so the next fsm() call retries the write.
            LOG_ERR("could not set the RGB LED: %d", err);
        }
        else
        {
            last_rgb = color;
        }
    }
    k_mutex_unlock(&rgb_lock);
    return err;
}

static void blink_handler(struct k_work *work)
{
    ARG_UNUSED(work);

    k_mutex_lock(&rgb_lock, K_FOREVER);
    if (k_uptime_get() >= blink_end_ms)
    {
        blinking = false;
        rgb_set(last_rgb);
    }
    else
    {
        blink_phase = !blink_phase;
        rgb_set(blink_phase ? blink_color : (rgb_t){0});
        k_work_reschedule(&blink_work, K_MSEC(blink_half_ms));
    }
    k_mutex_unlock(&rgb_lock);
}

int rgb_blink(rgb_t color, uint32_t period_ms, uint32_t duration_ms)
{
    if (period_ms < 2)
    {
        return -EINVAL;
    }

    k_mutex_lock(&rgb_lock, K_FOREVER);
    blink_color = color;
    blink_half_ms = period_ms / 2;
    blink_end_ms = k_uptime_get() + duration_ms;
    blink_phase = true;
    blinking = true;
    rgb_set(color);
    k_mutex_unlock(&rgb_lock);

    int ret = k_work_reschedule(&blink_work, K_MSEC(blink_half_ms));
    return (ret < 0) ? ret : 0;
}

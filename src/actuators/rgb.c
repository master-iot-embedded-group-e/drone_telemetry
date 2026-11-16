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
    // fsm() runs on every LDR sample (2 s): only touch the GPIOs when the
    // colour actually changes.
    if (rgb_equal(&color, &last_rgb))
        return 0;

    int err = rgb_set(color);
    if (err < 0)
    {
        // last_rgb is kept, so the next fsm() call retries the write.
        LOG_ERR("could not set the RGB LED: %d", err);
        return err;
    }
    last_rgb = color;
    return 0;
}

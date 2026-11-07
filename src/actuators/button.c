#include "button.h"
#include "gpio.h"
#include <zephyr/logging/log.h>

#define DEBOUNCE_DELAY_MS 60

LOG_MODULE_REGISTER(button, LOG_LEVEL_INF);

static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios);
static struct gpio_callback callback;
static struct k_work_delayable debounce_work;
static bool pressed;
static K_SEM_DEFINE(button_sem, 0, K_SEM_MAX_LIMIT);

static void debounce_handler(struct k_work *work)
{
    ARG_UNUSED(work);
    int value = gpio_get_value(&button);
    if (value < 0)
    {
        LOG_ERR("could not read button: %d", value);
        return;
    }

    bool active = value != 0;
    if (active && !pressed) k_sem_give(&button_sem);
    pressed = active;
}

static void button_changed(
    const struct device *dev,
    struct gpio_callback *cb,
    gpio_port_pins_t pins)
{
    ARG_UNUSED(dev);
    ARG_UNUSED(cb);
    ARG_UNUSED(pins);
    k_work_reschedule(&debounce_work, K_MSEC(DEBOUNCE_DELAY_MS));
}

int button_init(void)
{
    k_work_init_delayable(&debounce_work, debounce_handler);
    return gpio_input_init(&button, &callback, button_changed);
}

int button_wait(k_timeout_t timeout)
{
    return k_sem_take(&button_sem, timeout);
}

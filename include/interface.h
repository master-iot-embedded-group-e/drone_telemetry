
#ifndef INTERFACE_H
#define INTERFACE_H

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#define SENSORS_LOG_LEVEL LOG_LEVEL_INF

// Event to signal de ADC to stop
#define EV_ADC_ON BIT(0)
extern struct k_event e_enable_devices;

#define EV_BUTTON BIT(0)
#define EV_TICK BIT(1)
extern struct k_event e_inputs;

#endif /* INTERFACE_H */

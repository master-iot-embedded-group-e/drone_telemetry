
#ifndef INTERFACE_H
#define INTERFACE_H

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#define APP_LOG_LEVEL LOG_LEVEL_NONE

// Event to signal de ADC to stop
#define EV_ADC_ON BIT(0)
extern struct k_event e_enable_devices;

#define EV_BUTTON BIT(0)
#define EV_TICK BIT(1)
#define EV_IMU BIT(2) // new IMU sample (50 Hz), feeds the drone state
extern struct k_event e_inputs;

#endif /* INTERFACE_H */

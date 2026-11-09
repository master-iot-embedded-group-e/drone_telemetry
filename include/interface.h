
#ifndef INTERFACE_H
#define INTERFACE_H

#include <zephyr/kernel.h>

/* 1. Estructuras de datos que viajan entre hilos */
typedef struct
{
    uint16_t brightness;
} ldr_t;

/*
Read https://docs.zephyrproject.org/latest/kernel/services/data_passing/message_queues.html#defining-a-message-queue
*/
#define MAX_NUMBER_OF_MESSAGES 10
extern struct k_msgq q_ldr_data;
extern struct k_msgq q_gps_data;

// Event to signal de ADC to stop
#define EV_ADC_ON BIT(0)
extern struct k_event e_enable_devices;

#define EV_BUTTON BIT(0)
#define EV_LDR BIT(1)
extern struct k_event e_inputs;

#endif /* INTERFACE_H */

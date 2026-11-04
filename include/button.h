#ifndef BUTTON_H
#define BUTTON_H

#include <zephyr/kernel.h>

int button_init(void);
int button_wait(k_timeout_t timeout);

#endif /* BUTTON_H */
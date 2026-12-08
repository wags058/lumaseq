#ifndef LUMASEQ_LEDS_H
#define LUMASEQ_LEDS_H

#include <stdint.h>

/* configure all LEDs as outputs, initially off. */
int leds_init(void);

/* bits 0-3 control LED0-LED3. call after successful initialization. */
int leds_set_mask(uint8_t mask);

#endif
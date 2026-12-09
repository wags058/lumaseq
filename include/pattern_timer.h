#ifndef LUMASEQ_PATTERN_TIMER_H
#define LUMASEQ_PATTERN_TIMER_H
#include <stdint.h>

/* called in interrupt context: must be short and non-blocking. */
typedef void (*pattern_timer_handler_t)(void);

/* start periodic ticks. Call from the application thread. */
int pattern_timer_start(uint32_t interval_ms, pattern_timer_handler_t handler);

/* stop future ticks. */
void pattern_timer_stop(void);

#endif
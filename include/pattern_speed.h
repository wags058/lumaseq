#ifndef LUMASEQ_PATTERN_SPEED_H
#define LUMASEQ_PATTERN_SPEED_H

#include <stdbool.h>
#include <stdint.h>

#define PATTERN_SPEED_MIN_MS     100U
#define PATTERN_SPEED_MAX_MS     1000U
#define PATTERN_SPEED_DEFAULT_MS 400U
#define PATTERN_SPEED_STEP_MS    100U

void pattern_speed_reset(void);

uint32_t pattern_speed_get_ms(void);

/* Check whether an interval is one of the supported settings. */
bool pattern_speed_is_valid(uint32_t interval_ms);

/* Reject invalid intervals without changing the current setting. */
int pattern_speed_set_ms(uint32_t interval_ms);

/* Return true if the interval changed; false at the limit. */
bool pattern_speed_faster(void);
bool pattern_speed_slower(void);

#endif

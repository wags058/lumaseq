#include "pattern_speed.h"
#include <errno.h>

static uint32_t interval_ms = PATTERN_SPEED_DEFAULT_MS;

void pattern_speed_reset(void)
{
    interval_ms = PATTERN_SPEED_DEFAULT_MS;
}

uint32_t pattern_speed_get_ms(void)
{
    return interval_ms;
}

bool pattern_speed_faster(void)
{
    if (interval_ms <= PATTERN_SPEED_MIN_MS) {
        return false;
    }

    interval_ms -= PATTERN_SPEED_STEP_MS;
    return true;
}

bool pattern_speed_slower(void)
{
    if (interval_ms >= PATTERN_SPEED_MAX_MS) {
        return false;
    }

    interval_ms += PATTERN_SPEED_STEP_MS;
    return true;
}

bool pattern_speed_is_valid(uint32_t value_ms)
{
    return value_ms >= PATTERN_SPEED_MIN_MS &&
           value_ms <= PATTERN_SPEED_MAX_MS &&
           (value_ms - PATTERN_SPEED_MIN_MS) %
               PATTERN_SPEED_STEP_MS == 0U;
}

int pattern_speed_set_ms(uint32_t value_ms)
{
    if (!pattern_speed_is_valid(value_ms)) {
        return -EINVAL;
    }

    interval_ms = value_ms;

    return 0;
}

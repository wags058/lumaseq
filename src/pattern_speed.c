#include "pattern_speed.h"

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

#include "sequencer.h"
#include <errno.h>

#define CHASE_STEP_COUNT 4U
#define PAIRS_STEP_COUNT 2U

static uint8_t phase;
static enum sequencer_mode current_mode = SEQUENCER_MODE_CHASE;

int sequencer_set_mode(enum sequencer_mode mode)
{
    if (mode != SEQUENCER_MODE_CHASE &&
        mode != SEQUENCER_MODE_PAIRS) {
        return -EINVAL;
    }

    current_mode = mode;
    sequencer_reset();

    return 0;
}

enum sequencer_mode sequencer_get_mode(void)
{
    return current_mode;
}

void sequencer_reset(void)
{
    phase = 0U;
}

uint8_t sequencer_get_mask(void)
{
    if (current_mode == SEQUENCER_MODE_PAIRS) {
        return phase == 0U ? 0x05U : 0x0AU;
    }

    return (uint8_t)(1U << phase);
}

void sequencer_advance(void)
{
    uint8_t step_count =
        current_mode == SEQUENCER_MODE_CHASE
            ? CHASE_STEP_COUNT
            : PAIRS_STEP_COUNT;

    phase = (uint8_t)((phase + 1U) % step_count);
}
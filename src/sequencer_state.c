#include "sequencer_state.h"
#include "pattern_speed.h"

#include <errno.h>

int sequencer_state_encode(const struct sequencer_state *state, uint32_t revision, uint8_t *output,
                           size_t length)
{
    if (state == NULL || output == NULL) {
        return -EINVAL;
    }

    if (length != SEQUENCER_STATE_SIZE) {
        return -EMSGSIZE;
    }

    if ((state->mode != SEQUENCER_MODE_CHASE && state->mode != SEQUENCER_MODE_PAIRS) ||
        !pattern_speed_is_valid(state->interval_ms)) {
        return -EINVAL;
    }

    output[0] = (uint8_t)state->mode;
    output[1] = state->running ? 1U : 0U;
    output[2] = (uint8_t)state->interval_ms;
    output[3] = (uint8_t)(state->interval_ms >> 8);
    output[4] = (uint8_t)revision;
    output[5] = (uint8_t)(revision >> 8);
    output[6] = (uint8_t)(revision >> 16);
    output[7] = (uint8_t)(revision >> 24);

    return 0;
}

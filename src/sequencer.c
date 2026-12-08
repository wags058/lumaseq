#include "sequencer.h"
#define CHASE_STEP_COUNT 4U

static uint8_t phase;

void sequencer_reset(void) {
    phase = 0U;
}

uint8_t sequencer_get_mask(void) {
    return (uint8_t)(1U << phase);
}

void sequencer_advance(void) {
    phase = (uint8_t)((phase + 1U) % CHASE_STEP_COUNT);
}
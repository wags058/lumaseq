#ifndef LUMASEQ_SEQUENCER_STATE_H
#define LUMASEQ_SEQUENCER_STATE_H

#include "sequencer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEQUENCER_STATE_SIZE 8U
#define SEQUENCER_STATE_REVISION_OFFSET 4U

struct sequencer_state {
    enum sequencer_mode mode;
    bool running;
    uint16_t interval_ms;
};

/* Encode a validated snapshot and revision in little-endian wire format. */
int sequencer_state_encode(const struct sequencer_state *state, uint32_t revision, uint8_t *output,
                           size_t length);

#endif

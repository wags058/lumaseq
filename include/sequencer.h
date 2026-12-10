#ifndef LUMASEQ_SEQUENCER_H
#define LUMASEQ_SEQUENCER_H
#include <stdint.h>

enum sequencer_mode {
    SEQUENCER_MODE_CHASE,
    SEQUENCER_MODE_PAIRS
};

/* select a mode and reset its phase. Reject invalid modes. */
int sequencer_set_mode(enum sequencer_mode mode);

enum sequencer_mode sequencer_get_mode(void);

/* return the selected pattern to its first step.*/
void sequencer_reset(void);

/* get the LED mask for the current step */
uint8_t sequencer_get_mask(void);

/* advance to the next step, wrapping after the last step. */
void sequencer_advance(void);

#endif
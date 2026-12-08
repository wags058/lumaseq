#ifndef LUMASEQ_SEQUENCER_H
#define LUMASEQ_SEQUENCER_H
#include <stdint.h>

/* return the chase pattern to its first step.*/
void sequencer_reset(void);

/* get the LED mask for the current step */
uint8_t sequencer_get_mask(void);

/* advance to the next step, wrapping after the last step. */
void sequencer_advance(void);

#endif
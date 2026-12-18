#ifndef LUMASEQ_MORSE_NN_H
#define LUMASEQ_MORSE_NN_H

#include <stdint.h>

#define MORSE_NN_SAMPLES 64U
#define MORSE_NN_CLASSES 36U

/*
 * Run the selected quantized model on one 16 Hz amplitude envelope.
 * Returns an index into A-Z, then 0-9; logits are unnormalized scores.
 * All working memory is caller-thread stack storage; no heap is used.
 */
int morse_nn_predict(const uint8_t envelope[MORSE_NN_SAMPLES],
                     float logits[MORSE_NN_CLASSES]);

#endif

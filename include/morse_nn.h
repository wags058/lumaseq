#pragma once
#include <stdint.h>
/* Single worker owns this runtime; not reentrant. */
int morse_nn_predict(const uint8_t envelope[64], float logits[36]);

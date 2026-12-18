/*
 * Portable inference for the selected Conv1D / LSTM / ordinal-pooling model.
 * Matrices stay quantized in flash. Biases, states, and accumulation are float32.
 * Pool each recurrent output immediately: retaining all 64 outputs would waste
 * 30,720 bytes of RAM without changing the classifier's result.
 */
#include "morse_nn.h"

#include <math.h>
#include <string.h>

#include "morse_weights.inc"

enum {
    LSTM_UNITS = 120,
    LOCAL_FEATURES = 32,
    STEM_FEATURES = LOCAL_FEATURES + 1,
    ORDINAL_CLASSES = 6,
    SLOT_COUNT = 5,
    SLOT_FEATURES = 17,
    SLOT_INPUTS = SLOT_FEATURES + 1,
    SLOT_EMBEDDING = 24,
    ELEMENT_CLASSES = 3,
    CHARACTER_FEATURES = 64,
    CONTEXT_FEATURES = SLOT_COUNT * SLOT_EMBEDDING +
                       SLOT_COUNT * ELEMENT_CLASSES +
                       ORDINAL_CLASSES + 2 * LSTM_UNITS,
};

enum activation {
    LINEAR,
    RELU,
    TANH,
};

/* Add x * W to y. The scale is shared by every int8 weight in a matrix. */
static void matrix_accumulate(const struct matrix *matrix,
                              const float *input, float *output)
{
    for (unsigned row = 0; row < matrix->rows; row++) {
        float value = input[row] * matrix->scale;
        const int8_t *weights = matrix->w + row * matrix->cols;

        for (unsigned col = 0; col < matrix->cols; col++) {
            output[col] += value * weights[col];
        }
    }
}

static float sigmoid(float value)
{
    return 1.0f / (1.0f + expf(-value));
}

static void dense(const struct matrix *matrix, const float *bias,
                  const float *input, float *output, enum activation activation)
{
    memcpy(output, bias, matrix->cols * sizeof(float));
    matrix_accumulate(matrix, input, output);

    for (unsigned col = 0; col < matrix->cols; col++) {
        if (activation == RELU && output[col] < 0.0f) {
            output[col] = 0.0f;
        } else if (activation == TANH) {
            output[col] = tanhf(output[col]);
        }
    }
}

static void lstm_step(const struct matrix *kernel,
                      const struct matrix *recurrent, const float *bias,
                      const float *input, float *hidden, float *cell)
{
    /* Keras gate order is input, forget, cell candidate, output. */
    float gates[4 * LSTM_UNITS];

    memcpy(gates, bias, sizeof(gates));
    matrix_accumulate(kernel, input, gates);
    matrix_accumulate(recurrent, hidden, gates);

    for (unsigned unit = 0; unit < LSTM_UNITS; unit++) {
        cell[unit] = sigmoid(gates[LSTM_UNITS + unit]) * cell[unit] +
                     sigmoid(gates[unit]) * tanhf(gates[2 * LSTM_UNITS + unit]);
        hidden[unit] = sigmoid(gates[3 * LSTM_UNITS + unit]) * tanhf(cell[unit]);
    }
}

int morse_nn_predict(const uint8_t envelope[MORSE_NN_SAMPLES],
                     float logits[MORSE_NN_CLASSES])
{
    float hidden1[LSTM_UNITS] = {0};
    float cell1[LSTM_UNITS] = {0};
    float hidden2[LSTM_UNITS] = {0};
    float cell2[LSTM_UNITS] = {0};
    float slots[SLOT_COUNT][SLOT_INPUTS] = {{0}};
    float mass[ORDINAL_CLASSES] = {0};
    float mean[LSTM_UNITS] = {0};
    float maximum[LSTM_UNITS];

    for (unsigned unit = 0; unit < LSTM_UNITS; unit++) {
        maximum[unit] = -INFINITY;
    }

    for (unsigned time = 0; time < MORSE_NN_SAMPLES; time++) {
        float convolution_input[3];
        float stem[STEM_FEATURES];

        /* Causal kernel: two preceding samples, then the current sample. */
        for (unsigned tap = 0; tap < 3; tap++) {
            convolution_input[tap] = time + tap >= 2U ?
                envelope[time + tap - 2U] / 255.0f : 0.0f;
        }
        stem[0] = envelope[time] / 255.0f;
        dense(&local_features_kernel, B_local_features,
              convolution_input, stem + 1, RELU);
        lstm_step(&timing_lstm_1_kernel, &timing_lstm_1_recurrent,
                  B_timing_lstm_1, stem, hidden1, cell1);
        lstm_step(&timing_lstm_2_kernel, &timing_lstm_2_recurrent,
                  B_timing_lstm_2, hidden1, hidden2, cell2);

        float probability[ORDINAL_CLASSES];
        float projection[SLOT_FEATURES];
        float peak = -INFINITY;
        float total = 0.0f;

        dense(&ordinal_kernel, B_ordinal, hidden2, probability, LINEAR);
        for (unsigned ordinal = 0; ordinal < ORDINAL_CLASSES; ordinal++) {
            if (probability[ordinal] > peak) {
                peak = probability[ordinal];
            }
        }
        for (unsigned ordinal = 0; ordinal < ORDINAL_CLASSES; ordinal++) {
            probability[ordinal] = expf(probability[ordinal] - peak);
            total += probability[ordinal];
        }
        for (unsigned ordinal = 0; ordinal < ORDINAL_CLASSES; ordinal++) {
            probability[ordinal] /= total;
            mass[ordinal] += probability[ordinal] / MORSE_NN_SAMPLES;
        }

        projection[0] = envelope[time] / 255.0f;
        dense(&slot_projection_kernel, B_slot_projection,
              hidden2, projection + 1, TANH);
        for (unsigned slot = 0; slot < SLOT_COUNT; slot++) {
            for (unsigned feature = 0; feature < SLOT_FEATURES; feature++) {
                slots[slot][feature] += probability[slot + 1] *
                    projection[feature] / MORSE_NN_SAMPLES;
            }
        }
        for (unsigned unit = 0; unit < LSTM_UNITS; unit++) {
            mean[unit] += hidden2[unit] / MORSE_NN_SAMPLES;
            if (hidden2[unit] > maximum[unit]) {
                maximum[unit] = hidden2[unit];
            }
        }
    }

    float context[CONTEXT_FEATURES];
    float elements[SLOT_COUNT * ELEMENT_CLASSES];

    for (unsigned slot = 0; slot < SLOT_COUNT; slot++) {
        slots[slot][SLOT_FEATURES] = mass[slot + 1];
        dense(&slot_embedding_kernel, B_slot_embedding, slots[slot],
              context + slot * SLOT_EMBEDDING, RELU);
        dense(&elements_kernel, B_elements, context + slot * SLOT_EMBEDDING,
              elements + slot * ELEMENT_CLASSES, LINEAR);
    }

    /* Same concatenation order as the selected Keras character head. */
    unsigned offset = SLOT_COUNT * SLOT_EMBEDDING;

    memcpy(context + offset, elements, sizeof(elements));
    offset += SLOT_COUNT * ELEMENT_CLASSES;
    memcpy(context + offset, mass, sizeof(mass));
    offset += ORDINAL_CLASSES;
    memcpy(context + offset, mean, sizeof(mean));
    offset += LSTM_UNITS;
    memcpy(context + offset, maximum, sizeof(maximum));

    float features[CHARACTER_FEATURES];

    dense(&character_features_kernel, B_character_features,
          context, features, RELU);
    dense(&character_kernel, B_character, features, logits, LINEAR);

    int best = 0;

    for (unsigned character = 1; character < MORSE_NN_CLASSES; character++) {
        if (logits[character] > logits[best]) {
            best = (int)character;
        }
    }
    return best;
}

#include "sequencer_state.h"

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

ZTEST_SUITE(sequencer_state, NULL, NULL, NULL, NULL, NULL);

ZTEST(sequencer_state, test_running_chase_packet)
{
    const struct sequencer_state state = {
        .mode = SEQUENCER_MODE_CHASE,
        .running = true,
        .interval_ms = 500
    };
    const uint8_t expected[] = {
        0, 1, 0xF4, 0x01, 0x78, 0x56, 0x34, 0x12
    };
    uint8_t output[SEQUENCER_STATE_SIZE];

    zassert_equal(
        sequencer_state_encode(
            &state, 0x12345678U, output, sizeof(output)),
        0, "Could not encode state");
    zassert_mem_equal(output, expected, sizeof(expected),
                      "Incorrect packet encoding");
}

ZTEST(sequencer_state, test_stopped_pairs_packet)
{
    const struct sequencer_state state = {
        .mode = SEQUENCER_MODE_PAIRS,
        .running = false,
        .interval_ms = 1000
    };
    const uint8_t expected[] = {
        1, 0, 0xE8, 0x03, 0xFF, 0xFF, 0xFF, 0xFF
    };
    uint8_t output[SEQUENCER_STATE_SIZE];

    zassert_equal(
        sequencer_state_encode(
            &state, UINT32_MAX, output, sizeof(output)),
        0, "Could not encode stopped state");
    zassert_mem_equal(output, expected, sizeof(expected),
                      "Incorrect stopped packet");
}

ZTEST(sequencer_state, test_invalid_state_preserves_output)
{
    struct sequencer_state state = {
        .mode = (enum sequencer_mode)99,
        .running = false,
        .interval_ms = 500
    };
    uint8_t output[SEQUENCER_STATE_SIZE];
    uint8_t expected[SEQUENCER_STATE_SIZE];

    memset(output, 0xA5, sizeof(output));
    memcpy(expected, output, sizeof(expected));

    zassert_equal(
        sequencer_state_encode(&state, 0, output, sizeof(output)),
        -EINVAL, "Invalid mode accepted");
    zassert_mem_equal(output, expected, sizeof(output),
                      "Invalid mode changed output");

    state.mode = SEQUENCER_MODE_CHASE;
    state.interval_ms = 150;

    zassert_equal(
        sequencer_state_encode(&state, 0, output, sizeof(output)),
        -EINVAL, "Invalid interval accepted");
    zassert_mem_equal(output, expected, sizeof(output),
                      "Invalid interval changed output");
}

ZTEST(sequencer_state, test_invalid_arguments)
{
    const struct sequencer_state state = {
        .mode = SEQUENCER_MODE_CHASE,
        .running = false,
        .interval_ms = 500
    };
    uint8_t output[SEQUENCER_STATE_SIZE];

    zassert_equal(
        sequencer_state_encode(NULL, 0, output, sizeof(output)),
        -EINVAL, "NULL state accepted");
    zassert_equal(
        sequencer_state_encode(&state, 0, NULL, sizeof(output)),
        -EINVAL, "NULL output accepted");
    zassert_equal(
        sequencer_state_encode(&state, 0, output, sizeof(output) - 1),
        -EMSGSIZE, "Short output accepted");
    zassert_equal(
        sequencer_state_encode(&state, 0, output, sizeof(output) + 1),
        -EMSGSIZE, "Incorrect output length accepted");
}

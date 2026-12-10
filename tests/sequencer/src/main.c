#include "sequencer.h"

#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>
#include <errno.h>

/* Give every test the same starting state. */
static void before_each(void *fixture)
{
    (void)fixture;
    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_CHASE), 0,
                  "could not select chase mode");
}

ZTEST_SUITE(sequencer, NULL, NULL, before_each, NULL, NULL);

/** @brief Reset returns a progressed pattern to LED0. */
ZTEST(sequencer, test_reset)
{
    sequencer_advance();
    sequencer_advance();

    sequencer_reset();

    zassert_equal(sequencer_get_mask(), 0x01,
                  "Reset must select LED0");
}

/** @brief The chase illuminates each LED in order. */
ZTEST(sequencer, test_chase_order)
{
    const uint8_t expected[] = {
        0x01, 0x02, 0x04, 0x08
    };

    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        zassert_equal(sequencer_get_mask(), expected[i],
                      "Incorrect mask at step %u",
                      (unsigned int)i);

        sequencer_advance();
    }
}

/** @brief Advancing four steps returns to LED0. */
ZTEST(sequencer, test_wraparound)
{
    for (int i = 0; i < 4; i++) {
        sequencer_advance();
    }

    zassert_equal(sequencer_get_mask(), 0x01,
                  "Chase must wrap back to LED0");
}

/** @brief Reading the output does not advance the pattern. */
ZTEST(sequencer, test_read_preserves_state)
{
    sequencer_advance();
    sequencer_advance();

    zassert_equal(sequencer_get_mask(), 0x04,
                  "Expected LED2");

    zassert_equal(sequencer_get_mask(), 0x04,
                  "Reading the mask must preserve state");
}

/** @brief Pairs alternate correctly and wrap around. */
ZTEST(sequencer, test_pairs_order_and_wraparound)
{
    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_PAIRS), 0,
                  "Could not select pairs mode");

    const uint8_t expected[] = {
        0x05, 0x0A, 0x05, 0x0A
    };

    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        zassert_equal(sequencer_get_mask(), expected[i],
                      "Incorrect pairs mask");

        sequencer_advance();
    }

    zassert_equal(sequencer_get_mode(), SEQUENCER_MODE_PAIRS,
                  "Incorrect selected mode");
}

/** @brief Selecting either mode resets its phase. */
ZTEST(sequencer, test_mode_change_resets_phase)
{
    sequencer_advance();

    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_PAIRS), 0,
                  "Could not select pairs mode");

    zassert_equal(sequencer_get_mask(), 0x05,
                  "Pairs must start at their first step");

    sequencer_advance();

    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_CHASE), 0,
                  "Could not select chase mode");

    zassert_equal(sequencer_get_mask(), 0x01,
                  "Chase must start at LED0");
}

/** @brief Reset preserves the selected mode. */
ZTEST(sequencer, test_reset_preserves_mode)
{
    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_PAIRS), 0,
                  "Could not select pairs mode");

    sequencer_advance();
    sequencer_reset();

    zassert_equal(sequencer_get_mode(), SEQUENCER_MODE_PAIRS,
                  "Reset must preserve the mode");

    zassert_equal(sequencer_get_mask(), 0x05,
                  "Reset must return to the first pairs step");
}

/** @brief Invalid mode commands leave state unchanged. */
ZTEST(sequencer, test_invalid_mode_preserves_state)
{
    zassert_equal(sequencer_set_mode(SEQUENCER_MODE_PAIRS), 0,
                  "Could not select pairs mode");

    sequencer_advance();

    zassert_equal(
        sequencer_set_mode((enum sequencer_mode)99),
        -EINVAL,
        "Invalid mode must be rejected");

    zassert_equal(sequencer_get_mode(), SEQUENCER_MODE_PAIRS,
                  "Invalid mode changed the selected mode");

    zassert_equal(sequencer_get_mask(), 0x0A,
                  "Invalid mode changed the phase");
}
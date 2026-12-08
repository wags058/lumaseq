#include "sequencer.h"

#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

/* Give every test the same starting state. */
static void before_each(void *fixture)
{
    (void)fixture;
    sequencer_reset();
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
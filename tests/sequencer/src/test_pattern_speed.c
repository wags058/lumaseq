#include "pattern_speed.h"

#include <zephyr/ztest.h>

static void reset_speed(void *fixture)
{
    (void)fixture;
    pattern_speed_reset();
}

ZTEST_SUITE(pattern_speed, NULL, NULL, reset_speed, NULL, NULL);

/** @brief Default and reset interval are 400 ms. */
ZTEST(pattern_speed, test_default_and_reset)
{
    zassert_equal(pattern_speed_get_ms(), 400U,
                  "Expected default interval");

    pattern_speed_faster();
    pattern_speed_reset();

    zassert_equal(pattern_speed_get_ms(), 400U,
                  "Reset must restore 400 ms");
}

/** @brief Each adjustment changes the interval by 100 ms. */
ZTEST(pattern_speed, test_adjustment_steps)
{
    zassert_true(pattern_speed_faster(),
                 "Expected a faster setting");

    zassert_equal(pattern_speed_get_ms(), 300U,
                  "Expected 300 ms");

    zassert_true(pattern_speed_faster(),
                 "Expected another faster setting");

    zassert_equal(pattern_speed_get_ms(), 200U,
                  "Expected 200 ms");

    zassert_true(pattern_speed_slower(),
                 "Expected a slower setting");

    zassert_equal(pattern_speed_get_ms(), 300U,
                  "Expected 300 ms");
}

/** @brief Repeated faster commands stop at 100 ms. */
ZTEST(pattern_speed, test_minimum_limit)
{
    for (int i = 0; i < 20; i++) {
        pattern_speed_faster();
    }

    zassert_equal(pattern_speed_get_ms(), 100U,
                  "Interval must stop at 100 ms");

    zassert_false(pattern_speed_faster(),
                  "Adjustment at the limit must report no change");

    zassert_equal(pattern_speed_get_ms(), 100U,
                  "Interval must remain at 100 ms");
}

/** @brief Repeated slower commands stop at 1000 ms. */
ZTEST(pattern_speed, test_maximum_limit)
{
    for (int i = 0; i < 20; i++) {
        pattern_speed_slower();
    }

    zassert_equal(pattern_speed_get_ms(), 1000U,
                  "Interval must stop at 1000 ms");

    zassert_false(pattern_speed_slower(),
                  "Adjustment at the limit must report no change");

    zassert_equal(pattern_speed_get_ms(), 1000U,
                  "Interval must remain at 1000 ms");
}

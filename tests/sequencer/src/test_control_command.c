#include "control_command.h"
#include "pattern_speed.h"
#include "sequencer.h"

#include <errno.h>
#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

static void before_each_command(void *fixture)
{
    (void)fixture;
    pattern_speed_reset();
}

ZTEST_SUITE(
    control_command,
    NULL,
    NULL,
    before_each_command,
    NULL,
    NULL);

ZTEST(control_command, test_valid_commands)
{
    const struct {
        uint8_t bytes[CONTROL_COMMAND_SIZE];
        enum control_command_type type;
        uint16_t value;
    } cases[] = {
        {{1, 0, 0}, CONTROL_SET_MODE, SEQUENCER_MODE_CHASE},
        {{1, 1, 0}, CONTROL_SET_MODE, SEQUENCER_MODE_PAIRS},
        {{2, 0, 0}, CONTROL_SET_RUNNING, 0},
        {{2, 1, 0}, CONTROL_SET_RUNNING, 1},
        {{3, 0x64, 0x00}, CONTROL_SET_INTERVAL, 100},
        {{3, 0xF4, 0x01}, CONTROL_SET_INTERVAL, 500},
        {{3, 0xE8, 0x03}, CONTROL_SET_INTERVAL, 1000}
    };

    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        struct control_command command;

        zassert_equal(
            control_command_decode(
                cases[i].bytes,
                sizeof(cases[i].bytes),
                &command),
            0,
            "Valid command rejected");

        zassert_equal(command.type, cases[i].type,
                      "Incorrect operation");

        zassert_equal(command.value, cases[i].value,
                      "Incorrect decoded value");
    }
}

ZTEST(control_command, test_invalid_lengths_and_null)
{
    const uint8_t data[] = {1, 0, 0, 0};
    const size_t lengths[] = {0, 1, 2, 4};
    struct control_command command;

    for (size_t i = 0; i < ARRAY_SIZE(lengths); i++) {
        zassert_equal(
            control_command_decode(data, lengths[i], &command),
            -EMSGSIZE,
            "Invalid length accepted");
    }

    zassert_equal(
        control_command_decode(NULL, 3, &command),
        -EINVAL,
        "NULL input accepted");

    zassert_equal(
        control_command_decode(data, 3, NULL),
        -EINVAL,
        "NULL output accepted");
}

ZTEST(control_command, test_invalid_values_preserve_output)
{
    const uint8_t invalid[][CONTROL_COMMAND_SIZE] = {
        {0, 0, 0},
        {0xFF, 0, 0},
        {1, 2, 0},
        {1, 0, 1},
        {2, 2, 0},
        {2, 0, 1},
        {3, 0, 0},
        {3, 99, 0},
        {3, 150, 0},
        {3, 0xE9, 0x03}
    };

    for (size_t i = 0; i < ARRAY_SIZE(invalid); i++) {
        struct control_command command = {
            .type = CONTROL_SET_INTERVAL,
            .value = 700
        };

        zassert_equal(
            control_command_decode(
                invalid[i],
                sizeof(invalid[i]),
                &command),
            -EINVAL,
            "Invalid command accepted");

        zassert_equal(command.type, CONTROL_SET_INTERVAL,
                      "Invalid command changed output type");

        zassert_equal(command.value, 700,
                      "Invalid command changed output value");
    }
}

ZTEST(control_command, test_speed_setter_validation)
{
    const uint32_t valid[] = {100, 500, 1000};
    const uint32_t invalid[] = {0, 99, 150, 1001, UINT32_MAX};

    for (size_t i = 0; i < ARRAY_SIZE(valid); i++) {
        zassert_equal(pattern_speed_set_ms(valid[i]), 0,
                      "Valid interval rejected");

        zassert_equal(pattern_speed_get_ms(), valid[i],
                      "Interval was not applied");
    }

    zassert_equal(pattern_speed_set_ms(700), 0,
                  "Could not set initial interval");

    for (size_t i = 0; i < ARRAY_SIZE(invalid); i++) {
        zassert_equal(pattern_speed_set_ms(invalid[i]), -EINVAL,
                      "Invalid interval accepted");

        zassert_equal(pattern_speed_get_ms(), 700,
                      "Invalid interval changed speed");
    }
}

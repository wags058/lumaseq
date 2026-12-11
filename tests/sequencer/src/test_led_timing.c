#include "led_timing.h"

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

ZTEST_SUITE(led_timing, NULL, NULL, NULL, NULL, NULL);

ZTEST(led_timing, test_encoding)
{
    uint8_t output[LED_TIMING_SIZE];
    const uint8_t expected[] = {
        1, 1, 5, 0, 0x78, 0x56, 0x34, 0x12,
        0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01
    };
    zassert_ok(led_timing_encode(5, 0x12345678U,
        UINT64_C(0x0102030405060708), output, sizeof(output)));
    zassert_mem_equal(output, expected, sizeof(expected));
    zassert_ok(led_timing_encode(0, UINT32_MAX, UINT64_MAX, output, sizeof(output)));
    zassert_equal(output[1], 0);
    zassert_equal(output[2], 0);
    for (size_t i = 4; i < sizeof(output); i++) {
        zassert_equal(output[i], 0xFF);
    }
}

ZTEST(led_timing, test_validation_preserves_output)
{
    uint8_t output[LED_TIMING_SIZE];
    uint8_t expected[LED_TIMING_SIZE];
    memset(output, 0xA5, sizeof(output));
    memcpy(expected, output, sizeof(expected));
    zassert_equal(led_timing_encode(0x10, 0, 0, output, sizeof(output)), -EINVAL);
    zassert_equal(led_timing_encode(1, 0, 0, NULL, sizeof(output)), -EINVAL);
    zassert_equal(led_timing_encode(1, 0, 0, output, sizeof(output) - 1), -EMSGSIZE);
    zassert_equal(led_timing_encode(1, 0, 0, output, sizeof(output) + 1), -EMSGSIZE);
    zassert_mem_equal(output, expected, sizeof(output));
}

ZTEST(led_timing, test_queue_order_overflow_and_inflight_eviction)
{
    struct led_timing_buffer queue = {0};
    uint8_t packet[LED_TIMING_SIZE], first[LED_TIMING_SIZE];
    zassert_false(led_timing_buffer_peek(&queue, packet));
    zassert_false(led_timing_buffer_pop_if(&queue, packet));
    zassert_ok(led_timing_encode(1, 0, 0, first, sizeof(first)));
    led_timing_buffer_push(&queue, first);
    for (uint32_t i = 1; i <= LED_TIMING_QUEUE_CAPACITY; i++) {
        zassert_ok(led_timing_encode(2, i, i * 100U, packet, sizeof(packet)));
        led_timing_buffer_push(&queue, packet);
    }
    zassert_equal(queue.count, LED_TIMING_QUEUE_CAPACITY);
    zassert_false(led_timing_buffer_pop_if(&queue, first));
    for (uint32_t i = 1; i <= LED_TIMING_QUEUE_CAPACITY; i++) {
        zassert_true(led_timing_buffer_peek(&queue, packet));
        zassert_equal(packet[4], i);
        zassert_true(led_timing_buffer_pop_if(&queue, packet));
    }
    zassert_false(led_timing_buffer_peek(&queue, packet));
    led_timing_buffer_push(&queue, first);
    led_timing_buffer_reset(&queue);
    zassert_equal(queue.count, 0);
    zassert_false(led_timing_buffer_peek(&queue, packet));
}

#include "led_timing.h"

#include <errno.h>
#include <string.h>

int led_timing_encode(uint8_t mask, uint32_t sequence, uint64_t uptime_ms,
                      uint8_t *output, size_t length)
{
    if (output == NULL || (mask & 0xF0U) != 0U) {
        return -EINVAL;
    }
    if (length != LED_TIMING_SIZE) {
        return -EMSGSIZE;
    }

    output[0] = LED_TIMING_VERSION;
    output[1] = mask != 0U ? 1U : 0U;
    output[2] = mask;
    output[3] = 0U;
    for (size_t i = 0; i < 4U; i++) {
        output[4U + i] = (uint8_t)(sequence >> (i * 8U));
    }
    for (size_t i = 0; i < 8U; i++) {
        output[8U + i] = (uint8_t)(uptime_ms >> (i * 8U));
    }
    return 0;
}

void led_timing_buffer_reset(struct led_timing_buffer *buffer)
{
    buffer->head = 0U;
    buffer->count = 0U;
}

void led_timing_buffer_push(struct led_timing_buffer *buffer,
                            const uint8_t packet[LED_TIMING_SIZE])
{
    if (buffer->count == LED_TIMING_QUEUE_CAPACITY) {
        buffer->head = (buffer->head + 1U) % LED_TIMING_QUEUE_CAPACITY;
        buffer->count--;
    }
    size_t tail = (buffer->head + buffer->count) % LED_TIMING_QUEUE_CAPACITY;
    memcpy(buffer->packets[tail], packet, LED_TIMING_SIZE);
    buffer->count++;
}

bool led_timing_buffer_peek(const struct led_timing_buffer *buffer,
                            uint8_t packet[LED_TIMING_SIZE])
{
    if (buffer->count == 0U) {
        return false;
    }
    memcpy(packet, buffer->packets[buffer->head], LED_TIMING_SIZE);
    return true;
}

bool led_timing_buffer_pop_if(struct led_timing_buffer *buffer,
                              const uint8_t packet[LED_TIMING_SIZE])
{
    if (buffer->count == 0U ||
        memcmp(buffer->packets[buffer->head], packet, LED_TIMING_SIZE) != 0) {
        return false;
    }
    buffer->head = (buffer->head + 1U) % LED_TIMING_QUEUE_CAPACITY;
    buffer->count--;
    return true;
}

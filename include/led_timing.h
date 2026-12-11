#ifndef LUMASEQ_LED_TIMING_H
#define LUMASEQ_LED_TIMING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LED_TIMING_VERSION 1U
#define LED_TIMING_SIZE 16U
#define LED_TIMING_QUEUE_CAPACITY 32U

/* V1: version, running flag, LED mask, reserved, LE32 sequence, LE64 uptime ms. */
int led_timing_encode(uint8_t mask, uint32_t sequence, uint64_t uptime_ms,
                      uint8_t *output, size_t length);

/* Caller supplies synchronization; overflow evicts the oldest unsent report. */
struct led_timing_buffer {
    uint8_t packets[LED_TIMING_QUEUE_CAPACITY][LED_TIMING_SIZE];
    size_t head;
    size_t count;
};

void led_timing_buffer_reset(struct led_timing_buffer *buffer);
void led_timing_buffer_push(struct led_timing_buffer *buffer,
                            const uint8_t packet[LED_TIMING_SIZE]);
bool led_timing_buffer_peek(const struct led_timing_buffer *buffer,
                            uint8_t packet[LED_TIMING_SIZE]);
/* Do not discard a newer head if producers evicted the in-flight packet. */
bool led_timing_buffer_pop_if(struct led_timing_buffer *buffer,
                              const uint8_t packet[LED_TIMING_SIZE]);

#endif

#include <stdio.h>

void led_timing_test_encoding(void);
void led_timing_test_validation_preserves_output(void);
void led_timing_test_queue_order_overflow_and_inflight_eviction(void);

int main(void)
{
    led_timing_test_encoding();
    led_timing_test_validation_preserves_output();
    led_timing_test_queue_order_overflow_and_inflight_eviction();
    puts("3 portable LED timing tests passed.");
    return 0;
}

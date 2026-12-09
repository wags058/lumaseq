#include "pattern_timer.h"
#include <errno.h>
#include <zephyr/kernel.h>

static pattern_timer_handler_t tick_handler;

static void timer_expired(struct k_timer *timer) {
    (void)timer;
    tick_handler();
}

K_TIMER_DEFINE(pattern_timer, timer_expired, NULL);

int pattern_timer_start(uint32_t interval_ms, pattern_timer_handler_t handler) {
    if (interval_ms == 0U || handler == NULL) {
        return -EINVAL;
    }
    k_timer_stop(&pattern_timer);
    tick_handler = handler;

    k_timer_start(&pattern_timer, K_MSEC(interval_ms), K_MSEC(interval_ms));
    return 0;
}

void pattern_timer_stop(void) {
    k_timer_stop(&pattern_timer);
}
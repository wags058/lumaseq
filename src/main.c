#include "leds.h"
#include "sequencer.h"
#include "pattern_timer.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define CHASE_INTERVAL_MS 500
K_SEM_DEFINE(pattern_tick, 0, 1);

static void on_pattern_tick(void) {
    k_sem_give(&pattern_tick);
}

int main(void) {
    int ret = leds_init();

    if (ret < 0) {
        printk("LED initialization failed: %d\n", ret);
        return ret;
    }

    sequencer_reset();

    ret = leds_set_mask(sequencer_get_mask());
    if (ret < 0) {
        printk("Initial LED output failed: %d\n", ret);
        return ret;
    }

    ret = pattern_timer_start(CHASE_INTERVAL_MS, on_pattern_tick);
    if (ret < 0) {
        printk("Pattern timer start failed: %d\n", ret);
        return ret;
    }

    printk("LumaSeq: starting chase sequence\n");

    while(1) {
        ret = k_sem_take(&pattern_tick, K_FOREVER);
        if (ret < 0) {
            pattern_timer_stop();
            printk("Pattern wait failed: %d\n", ret);
            return ret;
        }

        sequencer_advance();

        ret = leds_set_mask(sequencer_get_mask());
        if (ret < 0) {
            printk("LED output failed: %d\n", ret);
            return ret;
        }
    }
}

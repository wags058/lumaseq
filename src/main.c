#include "leds.h"
#include "sequencer.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define CHASE_INTERVAL_MS 500

int main(void) {
    int ret = leds_init();

    if (ret < 0) {
        printk("LED initialization failed: %d\n", ret);
        return ret;
    }

    sequencer_reset();

    printk("LumaSeq: starting chase sequence\n");

    while(1) {
        ret = leds_set_mask(sequencer_get_mask());
        if (ret < 0) {
            printk("LED output failed: %d\n", ret);
            return ret;
        }
        k_msleep(CHASE_INTERVAL_MS);
        sequencer_advance();
    }
}
